//
// Created by Chen Tong on 2026/1/31.
//

#include "ReaderPage.h"

#include <algorithm>
#include <cstddef>
#include <sstream>
#include <string_view>

const float TOP_BAR_HEIGHT = 56.0f;         // 顶部导航栏高度
const float ADAPTER_PADDING_TOP = TOP_BAR_HEIGHT + 12.0f; // 顶栏下方的正文留白
const float ADAPTER_PADDING_BOTTOM = 30.0f; // 正文底部内边距
const float ADAPTER_PADDING_X = 24.0f;      // 正文左右内边距
constexpr size_t READ_CHUNK_BYTES = 32 * 1024;
constexpr size_t LAYOUT_WINDOW_BYTES = 128 * 1024;
constexpr int INITIAL_PAGE_COUNT = 10;
constexpr int PAGE_BATCH_SIZE = 20;

size_t findCanonicalTextStart(std::string_view text) {
    for (size_t index = 0; index < text.size(); ++index) {
        if (text[index] == '\r') {
            if (index + 1 < text.size() && text[index + 1] == '\n') {
                return index + 2;
            }
            return index + 1;
        }
        if (text[index] == '\n') {
            return index + 1;
        }
    }
    return std::string_view::npos;
}

/**
 * 书籍页面适配器
 * 使用 front+main 双段数据实现“从恢复点打开 + 向前补齐”
 */
class BookPageAdapter : public LFPageAdapter {
public:
    BookPageAdapter(const std::vector<SplitPage>& mainPages, float fontSize)
        : m_mainPages(mainPages), m_fontSize(fontSize) {}

    int getCount() override {
        return static_cast<int>(m_frontPages.size() + m_mainPages.size());
    }

    LFNode::Ptr createView() override {
        auto container = LFBox::create();
        container->matchParentWidth();
        container->matchParentHeight();

        auto contentText = std::make_shared<LFText>();
        contentText->setFontSize(m_fontSize);
        contentText->setLineHeight(1.6f);
        contentText->setTextColor(0xFF333333);
        contentText->setTextHAlign(LFTextHAlign::Left);
        contentText->setTextVAlign(LFTextVAlign::Top);
        contentText->matchParentWidth();
        contentText->matchParentHeight();
        contentText->setPadding(LFLayoutEdge::Top, ADAPTER_PADDING_TOP);
        contentText->setPadding(LFLayoutEdge::Bottom, ADAPTER_PADDING_BOTTOM);
        contentText->setPadding(LFLayoutEdge::Horizontal, ADAPTER_PADDING_X);

        auto footerText = std::make_shared<LFText>();
        footerText->setFontSize(11.0f);
        footerText->setTextColor(0xFFAAAAAA);
        footerText->setTextHAlign(LFTextHAlign::Center);
        footerText->setTextVAlign(LFTextVAlign::Center);

        container->addChild(contentText, LFBoxAlign::MatchParent);
        container->addChild(footerText, LFBoxAlign::BottomCenter, 0, -20.0f);
        return container;
    }

    void bindView(LFNode::Ptr view, int index) override {
        auto container = std::static_pointer_cast<LFBox>(view);
        auto children = container->getChildren();
        if (children.size() < 2) return;

        auto contentText = std::static_pointer_cast<LFText>(children[0]);
        auto footerText = std::static_pointer_cast<LFText>(children[1]);

        const SplitPage* page = getPage(index);
        if (page) {
            contentText->setText(page->text);
        } else {
            contentText->setText("");
        }

        std::stringstream ss;
        ss << (index + 1) << " / " << getCount();
        footerText->setText(ss.str());
    }

    void appendMainPages(const std::vector<SplitPage>& pages) {
        if (pages.empty()) return;
        m_mainPages.insert(m_mainPages.end(), pages.begin(), pages.end());
    }

    int prependFrontPages(const std::vector<SplitPage>& pages) {
        if (pages.empty()) return 0;
        m_frontPages.insert(m_frontPages.begin(), pages.begin(), pages.end());
        return static_cast<int>(pages.size());
    }

    size_t getPageStartOffset(int index) const {
        const SplitPage* page = getPage(index);
        return page ? page->startOffset : 0;
    }

private:
    const SplitPage* getPage(int index) const {
        if (index < 0) return nullptr;

        const int frontCount = static_cast<int>(m_frontPages.size());
        if (index < frontCount) {
            return &m_frontPages[index];
        }

        int mainIndex = index - frontCount;
        if (mainIndex >= 0 && mainIndex < static_cast<int>(m_mainPages.size())) {
            return &m_mainPages[mainIndex];
        }
        return nullptr;
    }

    std::vector<SplitPage> m_frontPages;
    std::vector<SplitPage> m_mainPages;
    float m_fontSize = 18.0f;
};

ReaderPage::Ptr ReaderPage::create(const std::string& bookId,
                                   const std::string& bookTitle,
                                   const std::string& filePath) {
    auto page = std::make_shared<ReaderPage>();
    page->initLayout(bookId, bookTitle, filePath);
    return page;
}

ReaderPage::ReaderPage() {
    setBackgroundColor(0xFFF6F1E1);
    m_progressStore = &FileReadingProgressStore::getInstance();
}

void ReaderPage::onDisappear() {
    persistCurrentProgress();
    LFPage::onDisappear();
}

void ReaderPage::onExit() {
    persistCurrentProgress();
    LFPage::onExit();
}

void ReaderPage::initLayout(const std::string& bookId,
                            const std::string& title,
                            const std::string& filePath) {
    m_bookId = bookId.empty() ? title : bookId;

    auto root = LFBox::create();
    root->matchParentWidth();
    root->matchParentHeight();

    m_pageView = LFPageView::create();
    m_pageView->matchParentWidth();
    m_pageView->matchParentHeight();

    std::weak_ptr<ReaderPage> weakSelf = std::static_pointer_cast<ReaderPage>(shared_from_this());
    m_pageView->setOnTap([weakSelf](const LFPoint&) {
        if (auto self = weakSelf.lock()) {
            self->toggleMenu();
        }
    });
    m_pageView->setOnPageChangeListener([weakSelf](int index) {
        if (auto self = weakSelf.lock()) {
            self->onPageChanged(index);
        }
    });

    root->addChild(m_pageView, LFBoxAlign::MatchParent);

    m_statusText = std::make_shared<LFText>();
    m_statusText->setText("正在加载...");
    m_statusText->setFontSize(16.0f);
    m_statusText->setTextColor(0xFF777777);
    m_statusText->setTextHAlign(LFTextHAlign::Center);
    m_statusText->setTextVAlign(LFTextVAlign::Center);
    m_statusText->matchParentWidth();
    m_statusText->matchParentHeight();
    root->addChild(m_statusText, LFBoxAlign::MatchParent);

    setupTopBar(title);
    root->addChild(m_topBar, LFBoxAlign::TopLeft);

    addChild(root);
    startStreaming(filePath);
}

size_t ReaderPage::sanitizeResumeOffset(size_t rawOffset) const {
    if (!m_contentReader || m_contentSize == 0) {
        return 0;
    }

    size_t offset = std::min(rawOffset, m_contentSize - 1);
    if (offset == 0) {
        return 0;
    }

    const size_t sampleStart = offset > 3 ? offset - 3 : 0;
    std::string sample;
    std::string error;
    if (!m_contentReader->readAt(sampleStart, offset - sampleStart + 1, sample, error)) {
        return 0;
    }

    size_t sampleOffset = sample.size() - 1;
    while (sampleOffset > 0 &&
           (static_cast<unsigned char>(sample[sampleOffset]) & 0xC0) == 0x80) {
        --sampleOffset;
    }
    return sampleStart + sampleOffset;
}

void ReaderPage::configureSplitConfig(float fontSize) {
    const float lineHeightScale = 1.6f;
    float windowW = LFEngine::getInstance().getWindowWidth();
    float windowH = LFEngine::getInstance().getWindowHeight();

    const float widthTolerance = 5.0f;
    float safeWidth = windowW - (ADAPTER_PADDING_X * 2.0f) - widthTolerance;
    if (safeWidth <= 0) safeWidth = 100.0f;

    float occupiedHeight = ADAPTER_PADDING_TOP + ADAPTER_PADDING_BOTTOM;
    float singleLineHeight = fontSize * lineHeightScale;
    float safetyBuffer = 5.0f;
    float safeHeight = windowH - occupiedHeight - safetyBuffer;
    if (safeHeight < singleLineHeight) safeHeight = singleLineHeight;

    m_splitConfig.width = safeWidth;
    m_splitConfig.height = safeHeight;
    m_splitConfig.fontSize = fontSize;
    m_splitConfig.lineHeight = lineHeightScale;
    m_splitConfig.fontFamily = kLFDefaultFontFamily;
}

void ReaderPage::startStreaming(const std::string& filePath) {
    const float fontSize = 18.0f;
    configureSplitConfig(fontSize);

    m_adapter = std::make_shared<BookPageAdapter>(
            std::vector<SplitPage>{},
            fontSize
    );
    m_pageView->setAdapter(m_adapter);

    std::string error;
    m_contentReader = BookContentReader::open(filePath, error);
    if (!m_contentReader) {
        markLoadError(error);
        return;
    }

    m_contentSize = m_contentReader->size();
    if (m_contentSize == 0) {
        showStatus("书籍内容为空", 0xFF999999);
        m_initialBatchReady = true;
        m_forwardFinished = true;
        m_backwardFinished = true;
        return;
    }

    size_t resumeOffset = 0;
    ReadingProgress progress;
    if (m_progressStore && m_progressStore->get(m_bookId, progress)) {
        resumeOffset = sanitizeResumeOffset(progress.pageStartOffset);
    }

    m_forwardBufferStart = resumeOffset;
    m_backwardBufferStart = resumeOffset;
    m_backwardAnchor = resumeOffset;
    if (resumeOffset == 0) {
        m_backwardReachedStart = true;
        m_backwardFinished = true;
    }

    std::weak_ptr<ReaderPage> weakSelf = std::static_pointer_cast<ReaderPage>(shared_from_this());
    LFEngine::getInstance().addFrameTask([weakSelf]() mutable -> bool {
        auto self = weakSelf.lock();
        if (!self) return false;

        self->advanceStreaming();
        if (self->m_streamFailed) return false;
        if (!self->m_initialBatchReady) return !self->m_forwardFinished;
        return !self->m_forwardFinished || !self->m_backwardFinished ||
               self->m_pendingViewRefresh;
    });
}

void ReaderPage::showStatus(const std::string& text, uint32_t color) {
    if (!m_statusText) return;
    m_statusText->setText(text);
    m_statusText->setTextColor(color);
    m_statusText->setVisible(true);
}

void ReaderPage::markLoadError(const std::string& error) {
    m_streamFailed = true;
    m_forwardFinished = true;
    m_backwardFinished = true;
    if (!m_initialBatchReady) {
        showStatus("读取失败：" + error, 0xFFFF4D4F);
    } else {
        LF_LOGI("Failed to read book content: %s", error.c_str());
    }
}

bool ReaderPage::readForwardChunk() {
    if (m_forwardReachedEnd || !m_contentReader) return true;
    const size_t offset = m_forwardBufferStart + m_forwardBuffer.size();
    if (offset >= m_contentSize) {
        m_forwardReachedEnd = true;
        return true;
    }

    std::string chunk;
    std::string error;
    if (!m_contentReader->readAt(offset, READ_CHUNK_BYTES, chunk, error)) {
        markLoadError(error);
        return false;
    }
    m_forwardBuffer.append(chunk);
    if (offset + chunk.size() >= m_contentSize) {
        m_forwardReachedEnd = true;
    }
    return true;
}

bool ReaderPage::readBackwardChunk() {
    if (m_backwardReachedStart || !m_contentReader) return true;
    const size_t readEnd = m_backwardBufferStart;
    if (readEnd == 0) {
        m_backwardReachedStart = true;
        return true;
    }

    const size_t readStart = readEnd > READ_CHUNK_BYTES
                                 ? readEnd - READ_CHUNK_BYTES
                                 : 0;
    std::string chunk;
    std::string error;
    if (!m_contentReader->readAt(readStart, readEnd - readStart, chunk, error)) {
        markLoadError(error);
        return false;
    }
    m_backwardBuffer.insert(0, chunk);
    m_backwardBufferStart = readStart;
    if (readStart == 0) {
        m_backwardReachedStart = true;
    }
    return true;
}

bool ReaderPage::splitForward(int maxPages, bool firstBatch) {
    if (m_forwardBuffer.empty()) return false;

    const size_t windowLength = std::min(
            m_forwardBuffer.size(),
            LAYOUT_WINDOW_BYTES
    );
    const bool endOfContent =
            m_forwardReachedEnd && windowLength == m_forwardBuffer.size();
    const SplitBatchResult result = TextSplitter::splitAvailable(
            std::string_view(m_forwardBuffer.data(), windowLength),
            m_forwardBufferStart,
            m_splitConfig,
            maxPages,
            endOfContent
    );

    if (result.pages.empty()) {
        if (endOfContent) {
            m_forwardBufferStart += m_forwardBuffer.size();
            m_forwardBuffer.clear();
            m_forwardFinished = true;
        }
        return false;
    }

    if (firstBatch && !m_forwardReachedEnd &&
        static_cast<int>(result.pages.size()) < maxPages) {
        return false;
    }

    auto adapter = std::dynamic_pointer_cast<BookPageAdapter>(m_adapter);
    if (!adapter) return false;

    adapter->appendMainPages(result.pages);
    const size_t consumed = std::min(result.consumedBytes, m_forwardBuffer.size());
    m_forwardBuffer.erase(0, consumed);
    m_forwardBufferStart += consumed;
    if (m_pageView->isTransitioning()) {
        m_pageView->notifyPagesAppended();
        m_pendingViewRefresh = true;
    } else {
        m_pageView->notifyDataSetChanged();
        m_pendingViewRefresh = false;
    }

    if (m_forwardReachedEnd && m_forwardBuffer.empty()) {
        m_forwardFinished = true;
    }
    if (firstBatch) {
        m_initialBatchReady = true;
        if (m_statusText) {
            m_statusText->setVisible(false);
        }
        persistCurrentProgress();
    }
    return true;
}

bool ReaderPage::splitBackward() {
    if (m_backwardBuffer.empty() || m_pageView->isTransitioning()) return false;

    size_t canonicalStart = 0;
    if (m_backwardBufferStart != 0) {
        canonicalStart = findCanonicalTextStart(m_backwardBuffer);
        if (canonicalStart == std::string_view::npos ||
            canonicalStart >= m_backwardBuffer.size()) {
            return false;
        }
    }

    const std::string_view window(
            m_backwardBuffer.data() + canonicalStart,
            m_backwardBuffer.size() - canonicalStart
    );
    std::vector<SplitPage> pages = TextSplitter::splitBackward(
            window,
            m_backwardBufferStart + canonicalStart,
            m_splitConfig,
            PAGE_BATCH_SIZE,
            m_backwardBufferStart + canonicalStart == 0
    );
    if (pages.empty()) {
        if (m_backwardReachedStart) {
            m_backwardFinished = true;
        }
        return false;
    }

    auto adapter = std::dynamic_pointer_cast<BookPageAdapter>(m_adapter);
    if (!adapter) return false;

    const size_t newAnchor = pages.front().startOffset;
    if (newAnchor < m_backwardBufferStart || newAnchor > m_backwardAnchor) {
        return false;
    }

    const int currentIndex = m_pageView->getCurrentItem();
    const int added = adapter->prependFrontPages(pages);
    m_backwardBuffer.resize(newAnchor - m_backwardBufferStart);
    m_backwardAnchor = newAnchor;

    m_pageView->notifyDataSetChanged();
    m_pageView->setCurrentItem(currentIndex + added, false);
    if (m_backwardAnchor == 0) {
        m_backwardFinished = true;
    }
    return true;
}

void ReaderPage::advanceStreaming() {
    if (m_pendingViewRefresh && !m_pageView->isTransitioning()) {
        m_pendingViewRefresh = false;
        m_pageView->notifyDataSetChanged();
    }

    if (!m_initialBatchReady) {
        if (!m_forwardReachedEnd) {
            readForwardChunk();
        }
        if (m_streamFailed) return;

        splitForward(INITIAL_PAGE_COUNT, true);
        if (!m_initialBatchReady && m_forwardFinished) {
            m_initialBatchReady = true;
            showStatus("书籍内容为空", 0xFF999999);
        }
        return;
    }

    if (!m_forwardFinished) {
        bool committed = splitForward(PAGE_BATCH_SIZE, false);
        if (!committed && !m_forwardReachedEnd) {
            if (readForwardChunk()) {
                splitForward(PAGE_BATCH_SIZE, false);
            }
        }
    }
    if (m_streamFailed) return;

    if (!m_backwardFinished) {
        bool committed = splitBackward();
        if (!committed && !m_backwardReachedStart) {
            if (readBackwardChunk()) {
                splitBackward();
            }
        }
    }
}

void ReaderPage::onPageChanged(int) {
    persistCurrentProgress();
}

void ReaderPage::persistCurrentProgress() {
    if (!m_progressStore || !m_pageView || m_bookId.empty()) return;

    auto adapter = std::dynamic_pointer_cast<BookPageAdapter>(m_adapter);
    if (!adapter || adapter->getCount() <= 0) return;

    int currentIndex = m_pageView->getCurrentItem();
    ReadingProgress progress;
    progress.pageIndex = currentIndex;
    progress.pageStartOffset = adapter->getPageStartOffset(currentIndex);
    progress.updatedAt = LFEngine::getInstance().getElapsedTime();
    if (!m_progressStore->put(m_bookId, progress)) {
        LF_LOGI("Failed to persist reading progress for book: %s", m_bookId.c_str());
    }
}

void ReaderPage::setupTopBar(const std::string& title) {
    m_topBar = LFLinear::createHorizontal();
    m_topBar->matchParentWidth();
    m_topBar->setHeight(TOP_BAR_HEIGHT);
    m_topBar->setBackgroundColor(0xFFFFFFFF);
    m_topBar->setGravity(LFAlignment::Start, LFAlignment::Center);
    m_topBar->setPadding(LFLayoutEdge::Horizontal, 10.0f);
    m_topBar->setShadow(0, 2, 8, 0, 0x1A000000);

    std::weak_ptr<ReaderPage> weakSelf = std::static_pointer_cast<ReaderPage>(shared_from_this());

    auto backBtn = LFButton::create();
    backBtn->setWidth(44);
    backBtn->setHeight(44);

    auto backIcon = std::make_shared<LFImage>();
    backIcon->setSrc("arrow-left.png");
    backIcon->setWidth(18);
    backIcon->setHeight(18);
    backIcon->setFit(LFImageFit::Fill);
    backBtn->addChild(backIcon, LFBoxAlign::Center);

    backBtn->setOnClick([weakSelf](LFButton*) {
        if (auto self = weakSelf.lock()) {
            if (auto nav = self->getNavigator()) {
                nav->pop();
            }
        }
    });

    auto titleText = std::make_shared<LFText>();
    titleText->setText(title);
    titleText->setFontSize(16);
    titleText->setTextColor(0xFF333333);

    m_topBar->addChild(backBtn);
    m_topBar->addChild(titleText);
    m_isMenuVisible = true;
}

void ReaderPage::toggleMenu() {
    m_isMenuVisible = !m_isMenuVisible;
    if (!m_topBar) return;

    float startY = m_topBar->getTranslateY();
    float endY = m_isMenuVisible ? 0.0f : -60.0f;

    auto anim = LFValueAnimator<float>::of(startY, endY);
    anim->setDuration(0.2f);
    anim->setEasing(LFEasingType::QuadOut);

    auto topBar = m_topBar;
    anim->addUpdateListener([topBar](float val) {
        topBar->setTranslate(0, val);
    });
    anim->start();
    LFGlobalAnimationManager::getInstance().addAnimator(anim);
}
