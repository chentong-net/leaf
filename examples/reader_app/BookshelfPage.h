//
// Created by Chen Tong on 2026/2/2.
//

#ifndef BOOKSHELFPAGE_H
#define BOOKSHELFPAGE_H

#include "BookModel.h"
#include "LFEngine.h"

#include <string>
#include <vector>

class BookshelfPage : public LFPage {
public:
    static std::shared_ptr<BookshelfPage> create();

protected:
    void onBeforeCalculateLayout(float ownerWidth, float ownerHeight) override;

private:
    void initUI();
    void setupStorage();
    void updateGridColumnsForLayoutWidth(float gridLayoutWidth);
    void refreshGrid();
    void addImportEntry();
    void addBookEntry(const BookRecord& book, int index);
    void startImportBook();
    void openBook(const BookRecord& book);
    void showDeleteConfirmation(const std::string& bookId);
    void deleteBook(const std::string& bookId);
    void setStatusText(const std::string& text, uint32_t color);

    std::shared_ptr<LFText> m_statusText;
    std::shared_ptr<LFGrid> m_grid;
    std::shared_ptr<LFOverlay> m_deleteOverlay;
    std::vector<LFNode::Ptr> m_gridItems;
    std::vector<BookRecord> m_books;
    std::string m_booksDirectory;
    std::string m_pendingDeleteBookId;
    bool m_importing = false;
    bool m_openingBook = false;
};

#endif // BOOKSHELFPAGE_H
