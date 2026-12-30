//
// Created by Chen Tong on 2026/2/22.
//

#ifndef BOOK_CONTENT_LOADER_H
#define BOOK_CONTENT_LOADER_H

#include <functional>
#include <memory>
#include <string>

struct BookContentLoadResult {
    bool ok = false;
    std::string content;
    std::string error;
};

using BookContentLoadCallback = std::function<void(const BookContentLoadResult&)>;

class BookContentReader {
public:
    using Ptr = std::shared_ptr<BookContentReader>;

    static Ptr open(const std::string& filePath, std::string& error);

    size_t size() const;
    bool readAt(size_t offset,
                size_t maxBytes,
                std::string& bytes,
                std::string& error);

private:
    struct Impl;

    explicit BookContentReader(std::shared_ptr<Impl> impl);

    std::shared_ptr<Impl> m_impl;
};

class BookContentLoader {
public:
    static BookContentLoadResult loadTextFile(const std::string& filePath);
    static void loadTextFileAsync(const std::string& filePath, BookContentLoadCallback callback);
};

#endif // BOOK_CONTENT_LOADER_H
