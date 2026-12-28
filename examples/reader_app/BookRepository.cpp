//
// Created by Chen Tong on 2026/2/22.
//

#include "BookRepository.h"

#include "LFJSONParser.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <limits>
#include <sstream>

#if defined(LEAF_PLATFORM_WINDOWS)
#include <windows.h>
#endif

namespace {

bool isValidUtf8(const std::string& text) {
    size_t i = 0;
    const size_t n = text.size();
    while (i < n) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        size_t need = 0;
        if ((c & 0x80) == 0x00) {
            ++i;
            continue;
        } else if ((c & 0xE0) == 0xC0) {
            need = 1;
            if (c < 0xC2) return false;
        } else if ((c & 0xF0) == 0xE0) {
            need = 2;
        } else if ((c & 0xF8) == 0xF0) {
            need = 3;
            if (c > 0xF4) return false;
        } else {
            return false;
        }

        if (i + need >= n) return false;
        for (size_t j = 1; j <= need; ++j) {
            const unsigned char cc = static_cast<unsigned char>(text[i + j]);
            if ((cc & 0xC0) != 0x80) return false;
        }

        if (need == 2) {
            const unsigned char c1 = static_cast<unsigned char>(text[i + 1]);
            if (c == 0xE0 && c1 < 0xA0) return false;
            if (c == 0xED && c1 >= 0xA0) return false;
        } else if (need == 3) {
            const unsigned char c1 = static_cast<unsigned char>(text[i + 1]);
            if (c == 0xF0 && c1 < 0x90) return false;
            if (c == 0xF4 && c1 >= 0x90) return false;
        }

        i += need + 1;
    }
    return true;
}

#if defined(LEAF_PLATFORM_WINDOWS)
std::string convertAcpToUtf8(const std::string& text) {
    if (text.empty()) return "";

    const int wideCount = MultiByteToWideChar(
        CP_ACP,
        MB_ERR_INVALID_CHARS,
        text.c_str(),
        static_cast<int>(text.size()),
        nullptr,
        0
    );
    if (wideCount <= 0) {
        return text;
    }

    std::wstring wide(static_cast<size_t>(wideCount), L'\0');
    const int wideConverted = MultiByteToWideChar(
        CP_ACP,
        MB_ERR_INVALID_CHARS,
        text.c_str(),
        static_cast<int>(text.size()),
        wide.data(),
        wideCount
    );
    if (wideConverted <= 0) {
        return text;
    }

    const int utf8Count = WideCharToMultiByte(
        CP_UTF8,
        0,
        wide.c_str(),
        static_cast<int>(wide.size()),
        nullptr,
        0,
        nullptr,
        nullptr
    );
    if (utf8Count <= 0) {
        return text;
    }

    std::string utf8(static_cast<size_t>(utf8Count), '\0');
    const int utf8Converted = WideCharToMultiByte(
        CP_UTF8,
        0,
        wide.c_str(),
        static_cast<int>(wide.size()),
        utf8.data(),
        utf8Count,
        nullptr,
        nullptr
    );
    if (utf8Converted <= 0) {
        return text;
    }
    return utf8;
}
#endif

std::string normalizeUtf8(const std::string& text) {
    if (text.empty()) return text;
    if (isValidUtf8(text)) return text;
#if defined(LEAF_PLATFORM_WINDOWS)
    return convertAcpToUtf8(text);
#else
    return text;
#endif
}

bool isAbsolutePath(const std::string& path) {
    if (path.empty()) return false;
    if (path[0] == '/' || path[0] == '\\') return true;
    return path.size() > 1 && std::isalpha(static_cast<unsigned char>(path[0])) && path[1] == ':';
}

bool hasParentComponent(const std::filesystem::path& path) {
    for (const auto& component : path) {
        if (component == "..") {
            return true;
        }
    }
    return false;
}

bool normalizeStoredBookPath(const std::filesystem::path& storedPath,
                             std::filesystem::path* normalizedPath) {
    if (!normalizedPath || storedPath.empty() || storedPath.is_absolute() ||
        storedPath.has_root_name() || storedPath.has_root_directory()) {
        return false;
    }

    const std::filesystem::path normalized = storedPath.lexically_normal();
    auto component = normalized.begin();
    if (component == normalized.end() || *component != std::filesystem::path("books")) {
        return false;
    }
    ++component;
    if (component == normalized.end() || normalized.filename().empty() ||
        hasParentComponent(normalized)) {
        return false;
    }

    *normalizedPath = normalized;
    return true;
}

bool makeRuntimeBookPath(const std::string& rootDirectory,
                         const std::filesystem::path& storedPath,
                         std::string* runtimePath) {
    if (!runtimePath || rootDirectory.empty()) {
        return false;
    }

    const std::filesystem::path normalizedRoot =
            std::filesystem::u8path(rootDirectory).lexically_normal();
    *runtimePath = (normalizedRoot / storedPath).lexically_normal().generic_u8string();
    return true;
}

bool makeStoredBookPath(const std::string& rootDirectory,
                        const std::string& filePath,
                        std::filesystem::path* storedPath) {
    if (!storedPath || rootDirectory.empty() || filePath.empty()) {
        return false;
    }

    const std::filesystem::path relativePath =
            std::filesystem::u8path(filePath).lexically_normal().lexically_relative(
                    std::filesystem::u8path(rootDirectory).lexically_normal()
            );
    return normalizeStoredBookPath(relativePath, storedPath);
}

bool migrateLegacyBookPath(const std::filesystem::path& filePath,
                           std::filesystem::path* storedPath) {
    if (!storedPath || !filePath.is_absolute()) {
        return false;
    }

    const std::filesystem::path normalized = filePath.lexically_normal();
    const std::filesystem::path fileName = normalized.filename();
    const std::filesystem::path booksDirectory = normalized.parent_path();
    const std::filesystem::path rootDirectory = booksDirectory.parent_path();
    if (fileName.empty() || booksDirectory.filename() != std::filesystem::path("books") ||
        rootDirectory.filename() != std::filesystem::path("reader_app")) {
        return false;
    }

    *storedPath = std::filesystem::path("books") / fileName;
    return true;
}

bool resolveStoredBookPath(const std::string& rootDirectory,
                           const std::string& storedPath,
                           std::string* runtimePath,
                           bool* migrated) {
    if (!runtimePath || !migrated) {
        return false;
    }

    *migrated = false;
    if (!isAbsolutePath(storedPath)) {
        std::filesystem::path normalizedPath;
        if (!normalizeStoredBookPath(std::filesystem::u8path(storedPath), &normalizedPath)) {
            return false;
        }
        return makeRuntimeBookPath(rootDirectory, normalizedPath, runtimePath);
    }

    std::filesystem::path migratedPath;
    if (!migrateLegacyBookPath(std::filesystem::u8path(storedPath), &migratedPath) ||
        !makeRuntimeBookPath(rootDirectory, migratedPath, runtimePath)) {
        return false;
    }
    *migrated = true;
    return true;
}

bool makeDeletionPath(const std::filesystem::path& filePath,
                      std::filesystem::path* deletionPath) {
    if (!deletionPath || filePath.empty()) {
        return false;
    }

    std::filesystem::path candidate = filePath;
    candidate += ".deleting";
    std::error_code ec;
    for (uint64_t suffix = 2; std::filesystem::exists(candidate, ec) && !ec; ++suffix) {
        candidate = filePath;
        candidate += ".deleting." + std::to_string(suffix);
    }
    if (ec) {
        return false;
    }

    *deletionPath = std::move(candidate);
    return true;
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

bool ensureParentDirectory(const std::string& filePath) {
    std::error_code ec;
    const auto parent = std::filesystem::u8path(filePath).parent_path();
    if (parent.empty()) return true;
    std::filesystem::create_directories(parent, ec);
    return !ec;
}

bool readTextFile(const std::string& path, std::string& out) {
    std::ifstream input(std::filesystem::u8path(path), std::ios::binary);
    if (!input.is_open()) {
        out.clear();
        return false;
    }

    std::ostringstream oss;
    oss << input.rdbuf();
    out = oss.str();
    return true;
}

bool writeTextFile(const std::string& path, const std::string& content) {
    if (!ensureParentDirectory(path)) {
        return false;
    }

    const std::filesystem::path targetPath = std::filesystem::u8path(path);
    std::filesystem::path temporaryPath = targetPath;
    temporaryPath += ".tmp";

    std::ofstream output(temporaryPath, std::ios::binary | std::ios::trunc);
    if (!output.is_open()) {
        return false;
    }
    output.write(content.data(), static_cast<std::streamsize>(content.size()));
    output.flush();
    const bool writeSucceeded = output.good();
    output.close();
    if (!writeSucceeded) {
        std::error_code removeError;
        std::filesystem::remove(temporaryPath, removeError);
        return false;
    }

#if defined(LEAF_PLATFORM_WINDOWS)
    const bool replaced = MoveFileExW(
            temporaryPath.wstring().c_str(),
            targetPath.wstring().c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH
    ) != 0;
#else
    const bool replaced = std::rename(
            temporaryPath.string().c_str(),
            targetPath.string().c_str()
    ) == 0;
#endif
    if (!replaced) {
        std::error_code removeError;
        std::filesystem::remove(temporaryPath, removeError);
    }
    return replaced;
}

std::string trimExtension(const std::string& fileName) {
    const size_t dot = fileName.find_last_of('.');
    if (dot == std::string::npos || dot == 0) {
        return fileName;
    }
    return fileName.substr(0, dot);
}

double sanitizeTimestamp(double value) {
    return std::isfinite(value) && value >= 0.0 ? value : 0.0;
}

bool isSafeInteger(double value, int digits) {
    return std::isfinite(value) && value >= 0.0 &&
           std::trunc(value) == value &&
           value < std::ldexp(1.0, digits);
}

} // namespace

BookRepository& BookRepository::getInstance() {
    static BookRepository instance;
    return instance;
}

bool BookRepository::initialize(const std::string& appSupportPath) {
    std::lock_guard<std::mutex> lock(m_mutex);

    if (appSupportPath.empty()) {
        return false;
    }

    m_rootDirectory = joinPath(appSupportPath, "reader_app");
    m_booksDirectory = joinPath(m_rootDirectory, "books");
    m_storeFilePath = joinPath(m_rootDirectory, "bookshelf.json");

    if (!ensureDirectory(m_rootDirectory) || !ensureDirectory(m_booksDirectory)) {
        return false;
    }

    m_initialized = true;
    if (!loadFromDiskLocked()) {
        m_initialized = false;
        return false;
    }
    return true;
}

bool BookRepository::isInitialized() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_initialized;
}

std::string BookRepository::getRootDirectory() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_rootDirectory;
}

std::string BookRepository::getBooksDirectory() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_booksDirectory;
}

std::vector<BookRecord> BookRepository::listBooks() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    auto books = m_books;
    std::sort(books.begin(), books.end(), [](const BookRecord& a, const BookRecord& b) {
        if (a.lastReadAt != b.lastReadAt) {
            return a.lastReadAt > b.lastReadAt;
        }
        return a.createdAt > b.createdAt;
    });
    return books;
}

bool BookRepository::upsertBook(const BookRecord& incoming) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_initialized || incoming.filePath.empty()) {
        return false;
    }

    BookRecord book = incoming;
    book.id = normalizeUtf8(book.id);
    book.title = normalizeUtf8(book.title);
    book.filePath = normalizeUtf8(book.filePath);
    book.mimeType = normalizeUtf8(book.mimeType);
    std::filesystem::path storedPath;
    if (!makeStoredBookPath(m_rootDirectory, book.filePath, &storedPath) ||
        !makeRuntimeBookPath(m_rootDirectory, storedPath, &book.filePath)) {
        return false;
    }
    if (book.title.empty()) {
        const size_t slash = book.filePath.find_last_of("/\\");
        const std::string fileName = slash == std::string::npos ? book.filePath : book.filePath.substr(slash + 1);
        book.title = trimExtension(fileName);
    }
    book.createdAt = sanitizeTimestamp(book.createdAt);
    book.lastReadAt = sanitizeTimestamp(book.lastReadAt);

    auto sameBook = [&book](const BookRecord& item) {
        if (!book.id.empty() && item.id == book.id) return true;
        if (!book.filePath.empty() && item.filePath == book.filePath) return true;
        if (!book.title.empty() && item.title == book.title && book.size > 0 && item.size == book.size) return true;
        return false;
    };

    const std::vector<BookRecord> previousBooks = m_books;
    auto it = std::find_if(m_books.begin(), m_books.end(), sameBook);
    if (it != m_books.end()) {
        const std::string existedId = it->id;
        const double existedCreatedAt = it->createdAt;
        if (!existedId.empty()) {
            book.id = existedId;
        }
        if (book.createdAt <= 0) {
            book.createdAt = existedCreatedAt;
        }
        *it = book;
    } else {
        m_books.push_back(book);
    }

    if (!persistToDiskLocked()) {
        m_books = previousBooks;
        return false;
    }
    return true;
}

bool BookRepository::removeBook(const std::string& bookId) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_initialized || bookId.empty()) {
        return false;
    }

    const auto bookIt = std::find_if(m_books.begin(), m_books.end(), [&bookId](const BookRecord& book) {
        return book.id == bookId;
    });
    if (bookIt == m_books.end()) {
        return false;
    }

    std::filesystem::path storedPath;
    if (!makeStoredBookPath(m_rootDirectory, bookIt->filePath, &storedPath)) {
        return false;
    }

    const std::filesystem::path filePath =
            (std::filesystem::u8path(m_rootDirectory) / storedPath).lexically_normal();
    std::error_code ec;
    const bool fileExists = std::filesystem::exists(filePath, ec);
    if (ec) {
        return false;
    }

    std::filesystem::path deletionPath;
    if (fileExists) {
        if (!makeDeletionPath(filePath, &deletionPath)) {
            return false;
        }
        std::filesystem::rename(filePath, deletionPath, ec);
        if (ec) {
            return false;
        }
    }

    const std::vector<BookRecord> previousBooks = m_books;
    m_books.erase(bookIt);
    if (!persistToDiskLocked()) {
        m_books = previousBooks;
        if (fileExists) {
            std::error_code rollbackError;
            std::filesystem::rename(deletionPath, filePath, rollbackError);
        }
        return false;
    }

    if (fileExists) {
        std::error_code cleanupError;
        std::filesystem::remove(deletionPath, cleanupError);
    }
    return true;
}

bool BookRepository::findBook(const std::string& bookId, BookRecord& outBook) const {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_initialized || bookId.empty()) {
        return false;
    }

    auto it = std::find_if(m_books.begin(), m_books.end(), [&bookId](const BookRecord& item) {
        return item.id == bookId;
    });
    if (it == m_books.end()) {
        return false;
    }

    outBook = *it;
    return true;
}

bool BookRepository::touchBook(const std::string& bookId, double timestamp) {
    std::lock_guard<std::mutex> lock(m_mutex);
    if (!m_initialized || bookId.empty() ||
        !std::isfinite(timestamp) || timestamp < 0.0) {
        return false;
    }

    auto it = std::find_if(m_books.begin(), m_books.end(), [&bookId](const BookRecord& item) {
        return item.id == bookId;
    });
    if (it == m_books.end()) {
        return false;
    }

    const double previousTimestamp = it->lastReadAt;
    it->lastReadAt = timestamp;
    if (!persistToDiskLocked()) {
        it->lastReadAt = previousTimestamp;
        return false;
    }
    return true;
}

bool BookRepository::loadFromDiskLocked() {
    m_books.clear();

    std::string raw;
    if (!readTextFile(m_storeFilePath, raw)) {
        return true;
    }

    if (raw.empty()) {
        return true;
    }

    bool migratedEncoding = false;
    bool migratedPaths = false;
    if (!isValidUtf8(raw)) {
        const std::string converted = normalizeUtf8(raw);
        if (converted != raw) {
            raw = converted;
            migratedEncoding = true;
        }
    }

    try {
        auto root = LFJSONParser::parse(raw);
        if (!root || !root->contains("books")) {
            return true;
        }

        auto& booksValue = root->at("books");
        if (!booksValue.isArray()) {
            return true;
        }

        for (auto& itemValue : booksValue.asArray()) {
            if (!itemValue.isObject()) {
                continue;
            }
            auto item = itemValue.asObject();
            BookRecord book;
            if (item->contains("id")) book.id = normalizeUtf8(item->at("id").asString());
            if (item->contains("title")) book.title = normalizeUtf8(item->at("title").asString());
            const std::string storedFilePath = item->contains("filePath")
                                               ? normalizeUtf8(item->at("filePath").asString())
                                               : "";
            if (item->contains("mimeType")) book.mimeType = normalizeUtf8(item->at("mimeType").asString());
            if (item->contains("size")) {
                const double size = item->at("size").asDouble();
                if (isSafeInteger(size, std::numeric_limits<int64_t>::digits)) {
                    book.size = static_cast<int64_t>(size);
                }
            }
            if (item->contains("createdAt")) {
                book.createdAt = sanitizeTimestamp(item->at("createdAt").asDouble());
            }
            if (item->contains("lastReadAt")) {
                book.lastReadAt = sanitizeTimestamp(item->at("lastReadAt").asDouble());
            }

            if (!book.id.empty() && !storedFilePath.empty()) {
                bool pathMigrated = false;
                std::string runtimeFilePath;
                if (resolveStoredBookPath(
                            m_rootDirectory,
                            storedFilePath,
                            &runtimeFilePath,
                            &pathMigrated
                    )) {
                    book.filePath = std::move(runtimeFilePath);
                    migratedPaths = migratedPaths || pathMigrated;
                    m_books.push_back(std::move(book));
                }
            }
        }

        if (migratedEncoding || migratedPaths) {
            return persistToDiskLocked();
        }
        return true;
    } catch (...) {
        m_books.clear();
        return false;
    }
}

bool BookRepository::persistToDiskLocked() const {
    std::ostringstream oss;
    oss << "{\"version\":2,\"books\":[";

    bool first = true;
    for (const auto& book : m_books) {
        if (book.id.empty() || book.filePath.empty()) {
            continue;
        }
        std::filesystem::path storedPath;
        if (!makeStoredBookPath(m_rootDirectory, book.filePath, &storedPath)) {
            return false;
        }
        if (!first) {
            oss << ',';
        }
        first = false;

        oss << '{'
            << "\"id\":\"" << escapeJson(book.id) << "\","
            << "\"title\":\"" << escapeJson(book.title) << "\","
            << "\"filePath\":\"" << escapeJson(storedPath.generic_u8string()) << "\","
            << "\"mimeType\":\"" << escapeJson(book.mimeType) << "\","
            << "\"size\":" << static_cast<long long>(book.size) << ','
            << "\"createdAt\":" << book.createdAt << ','
            << "\"lastReadAt\":" << book.lastReadAt
            << '}';
    }

    oss << "]}";
    return writeTextFile(m_storeFilePath, oss.str());
}

std::string BookRepository::escapeJson(const std::string& text) {
    std::string escaped;
    escaped.reserve(text.size() + 8);
    for (char c : text) {
        switch (c) {
            case '\\':
                escaped += "\\\\";
                break;
            case '"':
                escaped += "\\\"";
                break;
            case '\n':
                escaped += "\\n";
                break;
            case '\r':
                escaped += "\\r";
                break;
            case '\t':
                escaped += "\\t";
                break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buffer[7];
                    std::snprintf(
                            buffer,
                            sizeof(buffer),
                            "\\u%04x",
                            static_cast<unsigned char>(c)
                    );
                    escaped += buffer;
                } else {
                    escaped += c;
                }
                break;
        }
    }
    return escaped;
}
