//
// Created by Chen Tong on 2026/2/22.
//

#include "BookImportService.h"

#include "BookRepository.h"
#include "LFLocalTime.h"
#include "LFMainDispatcher.h"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <vector>

namespace {

constexpr size_t kCopyChunkSize = 256 * 1024;

BookImportResult makeError(const std::string& error, bool canceled = false) {
    BookImportResult result;
    result.ok = false;
    result.canceled = canceled;
    result.error = error;
    return result;
}

bool isAbsolutePath(const std::string& path) {
    if (path.empty()) return false;
    if (path[0] == '/' || path[0] == '\\') return true;
    return path.size() > 1 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':';
}

std::string joinPath(const std::string& base, const std::string& child) {
    if (base.empty()) return child;
    if (child.empty()) return base;
    if (isAbsolutePath(child)) return child;

    const char last = base.back();
    if (last == '/' || last == '\\') {
        return base + child;
    }
    return base + "/" + child;
}

bool ensureDirectory(const std::string& path) {
    if (path.empty()) return false;

    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::u8path(path), ec);
    return !ec;
}

std::string fileNameFromPath(const std::string& path) {
    const size_t slash = path.find_last_of("/\\");
    if (slash == std::string::npos) return path;
    return path.substr(slash + 1);
}

std::string trimExtension(const std::string& fileName) {
    const size_t dot = fileName.find_last_of('.');
    if (dot == std::string::npos || dot == 0) {
        return fileName;
    }
    return fileName.substr(0, dot);
}

void splitFileNameAndExtension(const std::string& fileName, std::string* baseName, std::string* extension) {
    if (!baseName || !extension) return;

    const size_t dot = fileName.find_last_of('.');
    if (dot == std::string::npos || dot == 0) {
        *baseName = fileName;
        extension->clear();
        return;
    }

    *baseName = fileName.substr(0, dot);
    *extension = fileName.substr(dot);
}

bool fileExists(const std::string& path) {
    std::error_code ec;
    return std::filesystem::exists(std::filesystem::u8path(path), ec) && !ec;
}

std::string sanitizeFileName(const std::string& fileName) {
    if (fileName.empty()) return "book.txt";

    std::string out;
    out.reserve(fileName.size());
    for (char c : fileName) {
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            out.push_back('_');
        } else {
            out.push_back(c);
        }
    }
    if (out.empty()) return "book.txt";
    return out;
}

std::string makeBookId(const std::string& stem) {
    return "book_" + stem;
}

bool isBookStemAvailable(const std::string& booksDirectory,
                         const std::string& stem,
                         const std::string& extension) {
    if (fileExists(joinPath(booksDirectory, stem + extension))) {
        return false;
    }

    BookRecord existingBook;
    return !BookRepository::getInstance().findBook(makeBookId(stem), existingBook);
}

std::string makeUniqueBookStem(const std::string& booksDirectory,
                               const std::string& extension) {
    const std::string timestamp = std::to_string(LFLocalTime::nowMillis());
    std::string stem = timestamp;
    uint64_t suffix = 2;
    while (!isBookStemAvailable(booksDirectory, stem, extension)) {
        stem = timestamp + "_" + std::to_string(suffix++);
    }
    return stem;
}

double nowSeconds() {
    const auto now = std::chrono::system_clock::now().time_since_epoch();
    return std::chrono::duration_cast<std::chrono::milliseconds>(now).count() / 1000.0;
}

bool copyFromPath(const std::string& sourcePath, std::ofstream& outFile, int64_t& bytesCopied) {
    bytesCopied = 0;
    std::ifstream inFile(std::filesystem::u8path(sourcePath), std::ios::binary);
    if (!inFile.is_open()) {
        return false;
    }

    std::vector<char> buffer(kCopyChunkSize);
    while (inFile.good()) {
        inFile.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
        const std::streamsize readCount = inFile.gcount();
        if (readCount <= 0) {
            break;
        }

        outFile.write(buffer.data(), readCount);
        if (!outFile.good()) {
            return false;
        }
        bytesCopied += static_cast<int64_t>(readCount);
    }

    return !inFile.bad();
}

void persistImportedBook(BookImportResult& result) {
    if (!result.ok) {
        return;
    }

    if (BookRepository::getInstance().upsertBook(result.book)) {
        return;
    }

    std::error_code error;
    std::filesystem::remove(
            std::filesystem::u8path(result.book.filePath),
            error
    );
    result.ok = false;
    result.error = "persist_bookshelf_failed";
}

struct FdCopyContext {
    LFFileInfo source;
    std::string destPath;
    std::string bookId;
    std::string safeTitle;
    std::string mimeType;
    size_t offset = 0;
    int64_t copiedBytes = 0;
    std::shared_ptr<std::ofstream> outFile;
    BookImportCallback callback;
};

void finishFdCopyWithError(const std::shared_ptr<FdCopyContext>& context, const std::string& error) {
    if (context->outFile && context->outFile->is_open()) {
        context->outFile->close();
    }
    if (!context->destPath.empty()) {
        std::error_code ec;
        std::filesystem::remove(std::filesystem::u8path(context->destPath), ec);
    }
    LFFilePicker::releaseFile(context->source);
    if (context->callback) {
        context->callback(makeError(error));
    }
}

void finishFdCopySuccess(const std::shared_ptr<FdCopyContext>& context) {
    if (context->outFile && context->outFile->is_open()) {
        context->outFile->close();
        if (context->outFile->fail()) {
            std::error_code ec;
            std::filesystem::remove(std::filesystem::u8path(context->destPath), ec);
            LFFilePicker::releaseFile(context->source);
            if (context->callback) {
                context->callback(makeError("close_target_failed"));
            }
            return;
        }
    }

    BookImportResult result;
    result.ok = true;
    result.book.id = context->bookId;
    result.book.title = context->safeTitle;
    result.book.filePath = context->destPath;
    result.book.mimeType = context->mimeType;
    result.book.size = context->copiedBytes;
    result.book.createdAt = nowSeconds();
    result.book.lastReadAt = result.book.createdAt;

    LFFilePicker::releaseFile(context->source);
    persistImportedBook(result);
    if (context->callback) {
        context->callback(result);
    }
}

void copyNextChunk(const std::shared_ptr<FdCopyContext>& context) {
    LFFileReadOptions readOptions;
    readOptions.offset = context->offset;
    readOptions.length = kCopyChunkSize;

    LFFilePicker::readFile(context->source, readOptions, [context](const LFFileReadResult& readResult) {
        if (!readResult.ok) {
            finishFdCopyWithError(context, readResult.error.empty() ? "read_source_failed" : readResult.error);
            return;
        }

        if (!context->outFile || !context->outFile->is_open()) {
            finishFdCopyWithError(context, "open_target_failed");
            return;
        }

        if (!readResult.bytes.empty()) {
            context->outFile->write(
                reinterpret_cast<const char*>(readResult.bytes.data()),
                static_cast<std::streamsize>(readResult.bytes.size())
            );
            if (!context->outFile->good()) {
                finishFdCopyWithError(context, "write_target_failed");
                return;
            }
        }

        context->offset += readResult.bytes.size();
        context->copiedBytes += static_cast<int64_t>(readResult.bytes.size());

        if (readResult.eof || readResult.bytes.empty()) {
            finishFdCopySuccess(context);
            return;
        }

        LFMainDispatcher::post([context]() mutable {
            copyNextChunk(context);
        });
    });
}

} // namespace

void BookImportService::pickAndImport(const std::string& booksDirectory, BookImportCallback callback) {
    if (!callback) return;

    LFFilePickerOptions options;
    options.mediaType = LFFilePickerMediaType::Any;
    options.copyToSandbox = true;

    LFFilePicker::pickFile(options, [booksDirectory, callback = std::move(callback)](const LFFilePickResult& pickResult) mutable {
        if (!pickResult.ok) {
            callback(makeError(pickResult.error.empty() ? "pick_failed" : pickResult.error, pickResult.canceled));
            return;
        }
        if (pickResult.canceled) {
            callback(makeError("pick_canceled", true));
            return;
        }
        importPickedFile(pickResult.file, booksDirectory, std::move(callback));
    });
}

void BookImportService::importPickedFile(const LFFileInfo& sourceFile,
                                         const std::string& booksDirectory,
                                         BookImportCallback callback) {
    if (!callback) return;

    if (booksDirectory.empty()) {
        LFFilePicker::releaseFile(sourceFile);
        callback(makeError("books_directory_empty"));
        return;
    }

    if (!ensureDirectory(booksDirectory)) {
        LFFilePicker::releaseFile(sourceFile);
        callback(makeError("create_books_directory_failed"));
        return;
    }

    const std::string sourceName = !sourceFile.name.empty() ? sourceFile.name : sourceFile.path;
    const std::string originalName = fileNameFromPath(sourceName);
    const std::string safeName = sanitizeFileName(originalName);
    std::string safeBaseName;
    std::string extension;
    splitFileNameAndExtension(safeName, &safeBaseName, &extension);

    const std::string originalTitle = trimExtension(originalName);
    const std::string title = originalTitle.empty() ? safeBaseName : originalTitle;
    const std::string stem = makeUniqueBookStem(booksDirectory, extension);
    const std::string bookId = makeBookId(stem);
    const std::string destPath = joinPath(booksDirectory, stem + extension);

    auto outFile = std::make_shared<std::ofstream>(std::filesystem::u8path(destPath), std::ios::binary | std::ios::trunc);
    if (!outFile->is_open()) {
        LFFilePicker::releaseFile(sourceFile);
        callback(makeError("open_target_failed"));
        return;
    }

    if (!sourceFile.path.empty()) {
        int64_t copiedBytes = 0;
        if (!copyFromPath(sourceFile.path, *outFile, copiedBytes)) {
            outFile->close();
            std::error_code ec;
            std::filesystem::remove(std::filesystem::u8path(destPath), ec);
            LFFilePicker::releaseFile(sourceFile);
            callback(makeError("copy_from_path_failed"));
            return;
        }

        outFile->close();
        if (outFile->fail()) {
            std::error_code ec;
            std::filesystem::remove(std::filesystem::u8path(destPath), ec);
            LFFilePicker::releaseFile(sourceFile);
            callback(makeError("close_target_failed"));
            return;
        }

        BookImportResult result;
        result.ok = true;
        result.book.id = bookId;
        result.book.title = title;
        result.book.filePath = destPath;
        result.book.mimeType = sourceFile.mimeType;
        result.book.size = copiedBytes > 0 ? copiedBytes : sourceFile.size;
        result.book.createdAt = nowSeconds();
        result.book.lastReadAt = result.book.createdAt;
        LFFilePicker::releaseFile(sourceFile);
        persistImportedBook(result);
        callback(result);
        return;
    }

    if (sourceFile.fileId.empty()) {
        outFile->close();
        LFFilePicker::releaseFile(sourceFile);
        callback(makeError("read_source_unavailable"));
        return;
    }

    auto context = std::make_shared<FdCopyContext>();
    context->source = sourceFile;
    context->destPath = destPath;
    context->bookId = bookId;
    context->safeTitle = title;
    context->mimeType = sourceFile.mimeType;
    context->outFile = outFile;
    context->callback = std::move(callback);
    copyNextChunk(context);
}
