//
// Created by Chen Tong on 2026/2/22.
//

#ifndef BOOK_CONTENT_LOADER_H
#define BOOK_CONTENT_LOADER_H

#include <memory>
#include <string>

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

#endif // BOOK_CONTENT_LOADER_H
