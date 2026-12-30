//
// Created by Leaf Engine Team.
// ReaderPage.h
//

#ifndef READERPAGE_H
#define READERPAGE_H

#include "BookContentLoader.h"
#include "LFEngine.h"
#include "ReadingProgressStore.h"
#include "TextSplitter.h"

class ReaderPage : public LFPage {
public:
    using Ptr = std::shared_ptr<ReaderPage>;

    /**
     * 创建阅读页
     * @param bookId 书籍唯一 id
     * @param bookTitle 书名
     * @param filePath 书籍文件路径
     */
    static Ptr create(const std::string& bookId,
                      const std::string& bookTitle,
                      const std::string& filePath);

    ReaderPage();
    virtual ~ReaderPage() = default;
    void onDisappear() override;
    void onExit() override;

private:
    void initLayout(const std::string& bookId,
                    const std::string& title,
                    const std::string& filePath);
    void setupTopBar(const std::string& title);
    void configureSplitConfig(float fontSize);
    void startStreaming(const std::string& filePath);
    void advanceStreaming();
    bool readForwardChunk();
    bool readBackwardChunk();
    bool splitForward(int maxPages, bool firstBatch);
    bool splitBackward();
    void showStatus(const std::string& text, uint32_t color);
    void markLoadError(const std::string& error);
    void persistCurrentProgress();
    void onPageChanged(int index);
    size_t sanitizeResumeOffset(size_t rawOffset) const;

    // 交互逻辑：切换菜单显示/隐藏
    void toggleMenu();

    // UI 组件
    std::shared_ptr<LFLinear> m_topBar;
    LFPageView::Ptr m_pageView;
    std::shared_ptr<LFText> m_statusText;

    // 状态
    bool m_isMenuVisible = true;

    LFPageAdapter::Ptr m_adapter;
    std::string m_bookId;
    SplitConfig m_splitConfig;
    IReadingProgressStore* m_progressStore = nullptr;

    BookContentReader::Ptr m_contentReader;
    size_t m_contentSize = 0;
    std::string m_forwardBuffer;
    size_t m_forwardBufferStart = 0;
    bool m_forwardReachedEnd = false;
    bool m_forwardFinished = false;

    std::string m_backwardBuffer;
    size_t m_backwardBufferStart = 0;
    size_t m_backwardAnchor = 0;
    bool m_backwardReachedStart = false;
    bool m_backwardFinished = false;

    bool m_initialBatchReady = false;
    bool m_streamFailed = false;
    bool m_pendingViewRefresh = false;
};

#endif // READERPAGE_H
