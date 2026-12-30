//
// Created by Chen Tong on 2026/2/22.
//

#include "BookContentLoader.h"

#include "LFEngine.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <sstream>
#include <utility>
#include <vector>

struct BookContentReader::Impl {
    std::filesystem::path path;
    std::ifstream file;
    size_t size = 0;
};

BookContentReader::BookContentReader(std::shared_ptr<Impl> impl)
    : m_impl(std::move(impl)) {}

BookContentReader::Ptr BookContentReader::open(
        const std::string& filePath,
        std::string& error) {
    error.clear();
    if (filePath.empty()) {
        error = "empty_path";
        return nullptr;
    }

    auto impl = std::make_shared<Impl>();
    impl->path = std::filesystem::u8path(filePath);

    std::error_code ec;
    const uintmax_t fileSize = std::filesystem::file_size(impl->path, ec);
    if (ec) {
        error = "open_file_failed";
        return nullptr;
    }
    if (fileSize > std::numeric_limits<size_t>::max()) {
        error = "file_too_large";
        return nullptr;
    }
    impl->size = static_cast<size_t>(fileSize);

    impl->file.open(impl->path, std::ios::binary);
    if (!impl->file.is_open()) {
        error = "open_file_failed";
        return nullptr;
    }
    return Ptr(new BookContentReader(std::move(impl)));
}

size_t BookContentReader::size() const {
    return m_impl ? m_impl->size : 0;
}

bool BookContentReader::readAt(size_t offset,
                               size_t maxBytes,
                               std::string& bytes,
                               std::string& error) {
    error.clear();
    bytes.clear();
    if (!m_impl) {
        error = "open_file_failed";
        return false;
    }
    if (offset >= m_impl->size || maxBytes == 0) {
        return true;
    }

    const size_t count = std::min(maxBytes, m_impl->size - offset);
    m_impl->file.clear();
    m_impl->file.seekg(static_cast<std::streamoff>(offset), std::ios::beg);
    if (!m_impl->file) {
        error = "seek_file_failed";
        return false;
    }

    bytes.resize(count);
    m_impl->file.read(bytes.data(), static_cast<std::streamsize>(count));
    if (!m_impl->file || m_impl->file.gcount() != static_cast<std::streamsize>(count)) {
        bytes.clear();
        error = "read_file_failed";
        return false;
    }
    return true;
}

BookContentLoadResult BookContentLoader::loadTextFile(const std::string& filePath) {
    BookContentLoadResult result;
    if (filePath.empty()) {
        result.error = "empty_path";
        return result;
    }

    std::ifstream file(std::filesystem::u8path(filePath), std::ios::binary);
    if (!file.is_open()) {
        result.error = "open_file_failed";
        return result;
    }

    std::ostringstream oss;
    oss << file.rdbuf();
    if (file.bad() || (file.fail() && !file.eof())) {
        result.error = "read_file_failed";
        return result;
    }

    result.ok = true;
    result.content = oss.str();
    return result;
}

void BookContentLoader::loadTextFileAsync(
        const std::string& filePath,
        BookContentLoadCallback callback) {
    if (!callback) {
        return;
    }
    if (filePath.empty()) {
        callback({false, "", "empty_path"});
        return;
    }

    struct LoadContext {
        std::string filePath;
        std::shared_ptr<std::ifstream> file;
        std::string content;
        std::vector<char> buffer = std::vector<char>(256 * 1024);
        BookContentLoadCallback callback;
    };
    auto context = std::make_shared<LoadContext>();
    context->filePath = filePath;
    context->callback = std::move(callback);

    LFEngine::getInstance().addFrameTask([context]() mutable {
        if (!context->file) {
            context->file = std::make_shared<std::ifstream>(
                    std::filesystem::u8path(context->filePath),
                    std::ios::binary
            );
            if (!context->file->is_open()) {
                context->callback({false, "", "open_file_failed"});
                return false;
            }
        }

        context->file->read(
                context->buffer.data(),
                static_cast<std::streamsize>(context->buffer.size())
        );
        const std::streamsize readCount = context->file->gcount();
        if (readCount > 0) {
            context->content.append(
                    context->buffer.data(),
                    static_cast<size_t>(readCount)
            );
        }

        if (context->file->bad()) {
            context->callback({false, "", "read_file_failed"});
            return false;
        }
        if (context->file->eof()) {
            BookContentLoadResult result;
            result.ok = true;
            result.content = std::move(context->content);
            context->callback(result);
            return false;
        }
        return true;
    });
}
