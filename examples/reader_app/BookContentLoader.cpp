//
// Created by Chen Tong on 2026/2/22.
//

#include "BookContentLoader.h"

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <utility>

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
