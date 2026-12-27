#include "KodaClientPage.h"

#include "AgentSettingsPanel.h"
#include "AgentPromptProfilesPanel.h"
#include "AgentTheme.h"
#include "ClipboardPlugin.h"
#include "KodaUi.h"
#include "event/LFEventDispatcher.h"
#include "LFMarkdownParser.h"
#include "LFMarkdownRenderer.h"
#include "text/LFTextLayout.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <utility>

namespace koda_client {

namespace {

constexpr uint32_t kLinkBlue = 0xFF2563EB;
constexpr uint32_t kUserBubble = 0xFFFAFAFA;
constexpr double kStreamingRefreshInterval = 0.05;
constexpr float kHairlineHeight = 1.0f;
constexpr float kStatusDotSize = 6.0f;
constexpr float kAssistantPartSpacing = 16.0f;
constexpr float kReasoningHeaderHeight = 32.0f;
constexpr float kReasoningAccentHeight = 18.0f;
constexpr float kReasoningExpandedBottomPadding = 8.0f;
constexpr float kMarkdownTopOpticalInset = 8.0f;
constexpr float kMarkdownBottomOpticalInset = 1.0f;
constexpr float kInteractionMaxHeight = 420.0f;
constexpr uint32_t kSelectedOptionBackground = 0xFFF0FDF4;

using namespace ui;

std::string compactDirectory(const std::string& directory) {
    const char* home = std::getenv("HOME");
    if (home && *home) {
        const std::string prefix(home);
        if (directory == prefix) return "~";
        if (directory.size() > prefix.size() &&
            directory.compare(0, prefix.size(), prefix) == 0 &&
            directory[prefix.size()] == '/') {
            return "~" + directory.substr(prefix.size());
        }
    }
    return directory;
}

std::string truncatedText(
        const std::string& value,
        size_t maxGraphemes) {
    if (maxGraphemes == 0 ||
        LFGraphemeCount(value) <= maxGraphemes) {
        return value;
    }
    const size_t keep = maxGraphemes > 1 ? maxGraphemes - 1 : 0;
    size_t offset = 0;
    for (size_t index = 0; index < keep; ++index) {
        const size_t next = LFNextGraphemeBoundary(value, offset);
        if (next <= offset) break;
        offset = next;
    }
    return value.substr(0, offset) + "…";
}

std::string formatTokens(long long value) {
    if (value < 1000) return std::to_string(value);
    std::ostringstream output;
    if (value < 1000000) {
        output << std::fixed << std::setprecision(value < 10000 ? 1 : 0)
               << (static_cast<double>(value) / 1000.0) << "k";
    } else {
        output << std::fixed << std::setprecision(1)
               << (static_cast<double>(value) / 1000000.0) << "m";
    }
    return output.str();
}

std::string relativeTime(long long value) {
    if (value <= 0) return {};
    const long long milliseconds = value > 100000000000LL
            ? value
            : value * 1000LL;
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
    const long long seconds = std::max<long long>(
            0,
            (now - milliseconds) / 1000LL);
    if (seconds < 60) return "刚刚";
    if (seconds < 3600) {
        return std::to_string(seconds / 60) + " 分钟前";
    }
    if (seconds < 86400) {
        return std::to_string(seconds / 3600) + " 小时前";
    }
    if (seconds < 172800) return "昨天";
    if (seconds < 604800) {
        return std::to_string(seconds / 86400) + " 天前";
    }
    const std::time_t time = static_cast<std::time_t>(milliseconds / 1000LL);
    const std::tm* local = std::localtime(&time);
    if (!local) return {};
    std::ostringstream output;
    output << (local->tm_mon + 1) << "月" << local->tm_mday << "日";
    return output.str();
}

std::string contentText(const std::vector<Content>& contents) {
    std::string value;
    for (const Content& content : contents) {
        std::string item;
        if (content.type == "text") {
            item = content.text;
        } else {
            item = "[附件 ";
            item += !content.name.empty()
                    ? content.name
                    : (!content.mime.empty() ? content.mime : content.type);
            item += "]";
        }
        if (item.empty()) continue;
        if (!value.empty()) value += "\n";
        value += item;
    }
    return value;
}

std::string toolOutputText(const ToolState& state) {
    const std::string content = contentText(state.content);
    if (!content.empty()) return content;
    if (!state.outputJson.empty()) return state.outputJson;
    if (!state.error.empty()) return state.error;
    return state.status == "pending" ? "执行中…" : "（工具执行完成，没有输出）";
}

LFMarkdownTheme markdownTheme() {
    LFMarkdownTheme theme;
    theme.backgroundColor = koda_client::theme::kBackground;
    theme.textColor = koda_client::theme::kText;
    theme.boldTextColor = koda_client::theme::kText;
    theme.italicTextColor = koda_client::theme::kTextDim;
    theme.headingColor = koda_client::theme::kText;
    theme.linkColor = kLinkBlue;
    theme.codeTextColor = koda_client::theme::kText;
    theme.inlineCodeTextColor = 0xFFBE123C;
    theme.inlineCodeBackgroundColor = koda_client::theme::kCodeBackground;
    theme.codeBlockBackgroundColor = koda_client::theme::kCodeBackground;
    theme.quoteBackgroundColor = koda_client::theme::kPanel;
    theme.quoteBarColor = koda_client::theme::kBorderStrong;
    theme.tableBorderColor = koda_client::theme::kBorder;
    theme.tableHeaderBackgroundColor = koda_client::theme::kPanel;
    theme.tableBodyBackgroundColor = koda_client::theme::kBackground;
    theme.dividerColor = koda_client::theme::kBorder;
    theme.headingFontSizes = {20.0f, 17.0f, 15.0f, 14.0f, 14.0f, 14.0f};
    theme.bodyFontSize = 14.0f;
    theme.codeFontSize = 12.5f;
    theme.lineHeight = 1.62f;
    theme.contentPadding = 0.0f;
    theme.blockSpacing = 12.0f;
    theme.headingSpacing = 8.0f;
    theme.listItemSpacing = 7.0f;
    theme.quoteBlockSpacing = 5.0f;
    return theme;
}

LFNode::Ptr createMarkdown(const std::string& markdown) {
    auto host = LFLinear::createVertical();
    host->matchParentWidth();
    host->wrapContentHeight();

    LFMarkdownView::LinkCallback onLinkTap =
            [](const std::string& destination) {
                LF_LOGI("Agent client link: %s", destination.c_str());
            };
    LFMarkdownTheme theme = markdownTheme();
    LFMarkdownRenderer renderer(theme, onLinkTap);
    host->addChild(renderer.render(LFMarkdownParser::parse(markdown)));
    return host;
}

void setRowHover(const std::shared_ptr<LFNode>& node,
                 uint32_t normal,
                 uint32_t hovered) {
    node->setBackgroundColor(normal);
    node->setOnHoverChange([weakNode = std::weak_ptr<LFNode>(node),
                            normal,
                            hovered](bool hoveredValue) {
        auto target = weakNode.lock();
        if (target) target->setBackgroundColor(
                hoveredValue ? hovered : normal);
    });
}

std::string taskPhaseLabel(const std::string& phase) {
    if (phase == "clarify") return "澄清需求";
    if (phase == "investigate") return "调查代码";
    if (phase == "plan") return "整理计划";
    if (phase == "execute") return "执行修改";
    if (phase == "finalize") return "收尾总结";
    if (phase == "blocked") return "遇到阻塞";
    return phase;
}

std::string taskOutcomeLabel(const std::string& status) {
    if (status == "success") return "已完成";
    if (status == "partial") return "部分完成";
    if (status == "blocked") return "已阻塞";
    if (status == "cancelled") return "已取消";
    return status;
}

} // namespace

std::shared_ptr<KodaClientPage> KodaClientPage::create(
        std::shared_ptr<KodaClientStore> store,
        bool mobile) {
    return std::shared_ptr<KodaClientPage>(
            new KodaClientPage(std::move(store), mobile));
}

KodaClientPage::KodaClientPage(
        std::shared_ptr<KodaClientStore> store,
        bool mobile)
    : m_store(std::move(store)), m_mobile(mobile) {
}

void KodaClientPage::mount(const LFPage::Ptr& page) {
    m_page = page;
    build();

    std::weak_ptr<KodaClientPage> weak = weak_from_this();
    m_store->setChangeHandler([weak](ChangeFlags changes) {
        if (auto self = weak.lock()) {
            self->handleStoreChanged(changes);
        }
    });
    refreshAll();
}

void KodaClientPage::build() {
    m_rootRow = LFLinear::createHorizontal();
    m_rootRow->matchParentWidth();
    m_rootRow->matchParentHeight();
    m_rootRow->setBackgroundColor(theme::kBackground);

    if (!m_mobile) {
        m_sidebarHost = LFLinear::createVertical();
        m_sidebarHost->setWidth(theme::kSidebarWidth);
        m_sidebarHost->matchParentHeight();
        m_sidebarHost->setBackgroundColor(theme::kPanel);
        m_rootRow->addChild(m_sidebarHost);
    }

    m_mainColumn = LFLinear::createVertical();
    m_mainColumn->setFlexGrow(1.0f);
    m_mainColumn->setFlexShrink(1.0f);
    m_mainColumn->matchParentHeight();
    m_mainColumn->setBackgroundColor(theme::kBackground);
    m_rootRow->addChild(m_mainColumn);

    m_headerHost = LFLinear::createVertical();
    m_headerHost->setHeight(theme::kHeaderHeight);
    m_headerHost->matchParentWidth();
    m_headerHost->setBackgroundColor(theme::kPanel);
    m_mainColumn->addChild(m_headerHost);

    m_topFiller = LFBox::create();
    m_topFiller->matchParentWidth();
    m_topFiller->setMinHeight(1.0f);
    m_topFiller->setFlexGrow(1.0f);
    m_topFiller->setDisplay(LFDisplay::None);
    m_mainColumn->addChild(m_topFiller);

    m_threadScroll = LFScrollView::createVertical();
    m_threadScroll->setFlexGrow(1.0f);
    m_threadScroll->setFlexShrink(1.0f);
    m_threadScroll->setFlexBasis(0.0f);
    m_threadScroll->setMinHeight(0.0f);
    m_threadScroll->matchParentWidth();
    m_threadScroll->setBackgroundColor(theme::kBackground);
    m_threadScroll->setBounces(true);
    m_mainColumn->addChild(m_threadScroll);

    m_threadContent = LFLinear::createVertical();
    m_threadContent->matchParentWidth();
    m_threadContent->wrapContentHeight();
    const float horizontalPadding =
            m_mobile ? 16.0f : theme::kContentPadding;
    m_threadContent->setPadding(
            LFLayoutEdge::Horizontal,
            horizontalPadding);
    m_threadContent->setPadding(LFLayoutEdge::Top, 20.0f);
    m_threadContent->setPadding(LFLayoutEdge::Bottom, 12.0f);
    m_threadScroll->addChild(m_threadContent);

    m_emptyLanding = LFLinear::createVertical();
    m_emptyLanding->matchParentWidth();
    m_emptyLanding->wrapContentHeight();
    m_emptyLanding->setPadding(
            LFLayoutEdge::Horizontal,
            horizontalPadding);
    m_emptyLanding->setPadding(LFLayoutEdge::Bottom, 18.0f);
    m_emptyLanding->setSpacing(10.0f);
    m_emptyLanding->setDisplay(LFDisplay::None);
    m_emptyLanding->setVisible(false);
    m_mainColumn->addChild(m_emptyLanding);

    auto emptyTitle = makeBlockText(
            "今天想让我做点什么？",
            m_mobile ? 24.0f : 28.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    emptyTitle->setTextHAlign(LFTextHAlign::Center);
    m_emptyLanding->addChild(emptyTitle);
    auto emptyHint = makeBlockText(
            m_mobile
                    ? "描述任务或提出问题。"
                    : "描述任务、提出问题，或让 Agent 检查当前项目。",
            13.5f,
            theme::kTextFaint);
    emptyHint->setTextHAlign(LFTextHAlign::Center);
    m_emptyLanding->addChild(emptyHint);

    m_taskHost = LFLinear::createVertical();
    m_taskHost->matchParentWidth();
    m_taskHost->wrapContentHeight();
    m_taskHost->setPadding(
            LFLayoutEdge::Horizontal,
            horizontalPadding);
    m_mainColumn->addChild(m_taskHost);

    m_interactionScroll = LFScrollView::createVertical();
    m_interactionScroll->matchParentWidth();
    m_interactionScroll->wrapContentHeight();
    m_interactionScroll->setMaxHeight(kInteractionMaxHeight);
    m_interactionScroll->setFlexShrink(1.0f);
    m_interactionScroll->setMinHeight(0.0f);
    m_interactionScroll->setBounces(true);
    m_mainColumn->addChild(m_interactionScroll);

    m_interactionHost = LFLinear::createVertical();
    m_interactionHost->matchParentWidth();
    m_interactionHost->wrapContentHeight();
    m_interactionHost->setPadding(
            LFLayoutEdge::Horizontal,
            horizontalPadding);
    m_interactionScroll->addChild(m_interactionHost);

    m_composerHost = LFLinear::createVertical();
    m_composerHost->matchParentWidth();
    m_composerHost->wrapContentHeight();
    m_composerHost->setPadding(
            LFLayoutEdge::Horizontal,
            horizontalPadding);
    m_composerHost->setPadding(LFLayoutEdge::Bottom, 8.0f);
    m_mainColumn->addChild(m_composerHost);

    m_bottomFiller = LFBox::create();
    m_bottomFiller->matchParentWidth();
    m_bottomFiller->setMinHeight(1.0f);
    m_bottomFiller->setFlexGrow(1.0f);
    m_bottomFiller->setDisplay(LFDisplay::None);
    m_mainColumn->addChild(m_bottomFiller);

    auto composer = LFLinear::createVertical();
    composer->matchParentWidth();
    composer->wrapContentHeight();
    composer->setSpacing(8.0f);
    composer->setPadding(
            LFLayoutEdge::Horizontal,
            m_mobile ? 10.0f : 14.0f);
    composer->setPadding(LFLayoutEdge::Top, 12.0f);
    composer->setPadding(LFLayoutEdge::Bottom, 10.0f);
    composer->setBackgroundColor(theme::kPanel);
    composer->setBorder(1.0f, theme::kBorder);
    composer->setBorderRadius(20.0f);
    composer->setShadow(
            0.0f,
            5.0f,
            20.0f,
            0.0f,
            0x0D09090B);
    m_composerHost->addChild(composer);

    m_attachmentHost = LFLinear::createHorizontal();
    m_attachmentHost->matchParentWidth();
    m_attachmentHost->wrapContentHeight();
    m_attachmentHost->setGravity(LFAlignment::Start, LFAlignment::Center);
    m_attachmentHost->setSpacing(8.0f);
    m_attachmentHost->setRowSpacing(8.0f);
    m_attachmentHost->setFlexWrap(LFWrap::Wrap);
    m_attachmentHost->setDisplay(LFDisplay::None);
    m_attachmentHost->setVisible(false);
    composer->addChild(m_attachmentHost);

    m_input = LFTextArea::create();
    m_input->matchParentWidth();
    m_input->setHeight(52.0f);
    m_input->setFontSize(15.0f);
    m_input->setLineHeight(1.55f);
    m_input->setTextColor(theme::kText);
    m_input->setPlaceholderColor(theme::kTextFaint);
    m_input->setCursorColor(theme::kText);
    m_input->setPlaceholder(
            m_mobile ? "发消息…" : "发消息…（Enter 发送，Shift+Enter 换行）");
    std::weak_ptr<KodaClientPage> weak = weak_from_this();
    std::weak_ptr<LFLinear> weakComposer = composer;
    m_input->setOnFocusChange(
            [weakComposer](bool focused) {
                if (auto target = weakComposer.lock()) {
                    target->setBorder(
                            1.0f,
                            focused
                                    ? theme::kBorderStrong
                                    : theme::kBorder);
                }
            });
    m_input->setOnChange([weak](const std::string&) {
        if (auto self = weak.lock()) {
            self->updateInputHeight();
            self->updateSendEnabled();
        }
    });
    m_input->setOnSubmit([weak](const std::string&) {
        if (auto self = weak.lock()) self->submitCurrentInput();
    });
    m_input->setOnShortcut(
            [weak](LFKeyCode key, uint32_t modifiers) {
                auto self = weak.lock();
                if (!self) return false;
                const bool command =
                        (modifiers & LFKeyModSuper) != 0;
                if (command && key == LFKeyCode::KeyV &&
                    clipboard_plugin::ClipboardPlugin::hasImage()) {
                    self->m_store->pasteImages();
                    return true;
                }
                if (command && key == LFKeyCode::KeyN) {
                    self->m_store->startNewSession();
                    return true;
                }
                if (command && key == LFKeyCode::Comma) {
                    self->showSettings();
                    return true;
                }
                if (command &&
                    (modifiers & LFKeyModShift) != 0 &&
                    key == LFKeyCode::KeyI) {
                    self->m_store->pickImages();
                    return true;
                }
                if (command &&
                    (modifiers & LFKeyModShift) != 0 &&
                    key == LFKeyCode::KeyM) {
                    self->showSessionActions();
                    return true;
                }
                if (key == LFKeyCode::Escape &&
                    self->m_store->running()) {
                    self->m_store->interrupt();
                    return true;
                }
                return false;
            });
    composer->addChild(m_input);

    auto toolbar = LFLinear::createHorizontal();
    toolbar->matchParentWidth();
    toolbar->wrapContentHeight();
    toolbar->setGravity(LFAlignment::End, LFAlignment::Center);
    toolbar->setSpacing(6.0f);
    toolbar->setRowSpacing(6.0f);
    toolbar->setFlexWrap(LFWrap::Wrap);
    composer->addChild(toolbar);

    m_addImageButton = makeIconButton(
            "icon_add.png",
            36.0f,
            18.0f,
            theme::kHover,
            theme::kBorder,
            theme::kBorder,
            18.0f);
    m_addImageButton->setOnClick([store = m_store](LFButton*) {
        store->pickImages();
    });
    toolbar->addChild(m_addImageButton);

    auto toolbarSpacer = LFBox::create();
    toolbarSpacer->setMinWidth(1.0f);
    toolbarSpacer->setFlexGrow(1.0f);
    toolbar->addChild(toolbarSpacer);

    auto configureDropdown = [](const std::shared_ptr<LFDropdown>& dropdown,
                                float width) {
        dropdown->setWidth(width);
        dropdown->setHeight(36.0f);
        dropdown->setFlexShrink(0.0f);
        dropdown->setDisplayMode(LFDropdownDisplayMode::Popup);
        dropdown->setOptionHeight(36.0f);
        dropdown->setMaxPanelHeight(240.0f);
        dropdown->setFontSize(12.0f);
        dropdown->setCornerRadius(18.0f);
        dropdown->setBorderColor(theme::kBorder);
        dropdown->setTriggerBackgroundColor(theme::kHover, theme::kBorder);
        dropdown->setPanelBackgroundColor(theme::kPanel);
        dropdown->setOptionBackgroundColor(
                theme::kPanel,
                theme::kHover,
                theme::kHover);
        dropdown->setTextColor(theme::kTextDim);
        dropdown->setSelectedTextColor(theme::kText);
        dropdown->setPlaceholderColor(theme::kTextFaint);
        dropdown->setIndicatorText("", "");
        if (dropdown->getTriggerButton()) {
            dropdown->getTriggerButton()->setHeight(36.0f);
        }
    };

    m_modelDropdown = LFDropdown::create();
    configureDropdown(m_modelDropdown, m_mobile ? 118.0f : 128.0f);
    m_modelDropdown->setPlaceholder("模型配置");
    m_modelDropdown->setOnSelectionChanged(
            [weak](int index, const std::string&) {
                auto self = weak.lock();
                if (!self || self->m_updatingDropdowns ||
                    index < 0 ||
                    index >= static_cast<int>(self->m_modelOptionIDs.size())) {
                    return;
                }
                self->m_store->setModelConfigID(
                        self->m_modelOptionIDs[static_cast<size_t>(index)]);
            });
    toolbar->addChild(makeIcon("icon_bolt.png", 15.0f));
    toolbar->addChild(m_modelDropdown);

    m_profileDropdown = LFDropdown::create();
    configureDropdown(m_profileDropdown, m_mobile ? 72.0f : 80.0f);
    m_profileDropdown->setPlaceholder("提示配置");
    m_profileDropdown->setOnSelectionChanged(
            [weak](int index, const std::string&) {
                auto self = weak.lock();
                if (!self || self->m_updatingDropdowns ||
                    index < 0 ||
                    index >= static_cast<int>(self->m_profileOptionIDs.size())) {
                    return;
                }
                self->m_store->setPromptProfileID(
                        self->m_profileOptionIDs[static_cast<size_t>(index)]);
            });
    toolbar->addChild(m_profileDropdown);

    m_reasoningDropdown = LFDropdown::create();
    configureDropdown(m_reasoningDropdown, m_mobile ? 88.0f : 96.0f);
    m_reasoningDropdown->setPlaceholder("思考强度");
    m_reasoningDropdown->setOnSelectionChanged(
            [weak](int index, const std::string&) {
                auto self = weak.lock();
                if (!self || self->m_updatingDropdowns ||
                    index < 0 ||
                    index >= static_cast<int>(self->m_reasoningOptions.size())) {
                    return;
                }
                self->m_store->setReasoningEffort(
                        self->m_reasoningOptions[static_cast<size_t>(index)]);
            });
    toolbar->addChild(m_reasoningDropdown);

    m_stopButton = makeButton(
            "停止生成",
            36.0f,
            theme::kDanger,
            0xFFFFFFFF);
    m_stopButton->setWidth(88.0f);
    m_stopButton->setClickEffect(LFClickEffect::None);
    m_stopButton->setBorder(0.0f, 0x00000000);
    m_stopButton->setBorderRadius(9.0f);
    m_stopButton->setFontSize(12.5f);
    m_stopButton->setOnClick([store = m_store](LFButton*) {
        store->interrupt();
    });
    toolbar->addChild(m_stopButton);

    m_sendButton = makeButton(
            "发送",
            36.0f,
            theme::kAccentSoft,
            theme::kText);
    m_sendButton->setWidth(66.0f);
    m_sendButton->setClickEffect(LFClickEffect::None);
    m_sendButton->setBorder(0.0f, theme::kBorder);
    m_sendButton->setBorderRadius(12.0f);
    m_sendButton->setFontSize(13.0f);
    m_sendButton->setFontWeight(LFFontWeight::Medium);
    m_sendButton->setOnClick([weak](LFButton*) {
        if (auto self = weak.lock()) self->submitCurrentInput();
    });
    toolbar->addChild(m_sendButton);

    m_statusHost = LFLinear::createVertical();
    m_statusHost->matchParentWidth();
    m_statusHost->wrapContentHeight();
    m_mainColumn->addChild(m_statusHost);

    if (auto page = m_page.lock()) {
        page->addChild(m_rootRow);
    }
}

void KodaClientPage::handleStoreChanged(ChangeFlags changes) {
    if ((changes & static_cast<ChangeFlags>(Change::Connection)) != 0 ||
        (changes & static_cast<ChangeFlags>(Change::Sidebar)) != 0) {
        scheduleSidebarRefresh();
    }
    if ((changes & static_cast<ChangeFlags>(Change::Conversation)) != 0) {
        scheduleThreadRefresh();
    }
    if ((changes & static_cast<ChangeFlags>(Change::Permissions)) != 0 ||
        (changes & static_cast<ChangeFlags>(Change::Task)) != 0) {
        refreshInteractions();
    }
    if ((changes & static_cast<ChangeFlags>(Change::Composer)) != 0) {
        refreshComposer();
    }
    if ((changes & static_cast<ChangeFlags>(Change::Connection)) != 0 ||
        (changes & static_cast<ChangeFlags>(Change::Status)) != 0) {
        refreshHeader();
        refreshStatus();
    }
}

void KodaClientPage::scheduleSidebarRefresh() {
    if (m_sidebarRefreshQueued) return;
    m_sidebarRefreshQueued = true;
    std::weak_ptr<KodaClientPage> weak = weak_from_this();
    LFEngine::getInstance().addFrameTask([weak]() {
        auto self = weak.lock();
        if (!self) return false;
        self->m_sidebarRefreshQueued = false;
        self->refreshSidebar();
        return false;
    });
}

void KodaClientPage::scheduleThreadRefresh() {
    if (m_threadRefreshQueued) return;
    m_threadRefreshQueued = true;
    std::weak_ptr<KodaClientPage> weak = weak_from_this();
    LFEngine::getInstance().addFrameTask([weak]() {
        auto self = weak.lock();
        if (!self) return false;
        const double now = LFEngine::getInstance().getElapsedTime();
        if (self->m_store->running() &&
            now - self->m_lastThreadRefreshTime <
                    kStreamingRefreshInterval) {
            return true;
        }
        self->m_threadRefreshQueued = false;
        self->m_lastThreadRefreshTime = now;
        self->refreshThread();
        return false;
    });
}

void KodaClientPage::scheduleThreadScrollToBottom() {
    if (!m_threadPinnedToBottom) return;
    std::weak_ptr<KodaClientPage> weak = weak_from_this();
    LFEngine::getInstance().addFrameTask([weak]() {
        auto self = weak.lock();
        if (self && self->m_threadScroll) {
            self->m_threadScroll->scrollTo(-1.0e9f, false);
        }
        return false;
    });
}

void KodaClientPage::refreshAll() {
    refreshSidebar();
    refreshHeader();
    refreshThread();
    refreshInteractions();
    refreshComposer();
    refreshStatus();
}

void KodaClientPage::refreshSidebar() {
    if (!m_sidebarHost) return;
    clearChildren(m_sidebarHost);

    auto brand = LFLinear::createHorizontal();
    brand->matchParentWidth();
    brand->setHeight(60.0f);
    brand->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    brand->setGravity(LFAlignment::Start, LFAlignment::Center);
    brand->setSpacing(8.0f);
    m_sidebarHost->addChild(brand);

    auto logo = LFBox::create();
    logo->setWidth(30.0f);
    logo->setHeight(30.0f);
    logo->setBackgroundColor(theme::kPanel);
    logo->setBorder(1.0f, theme::kBorder);
    logo->setBorderRadius(8.0f);
    logo->addChild(makeIcon("icon_leaf.png", 18.0f), LFBoxAlign::Center);
    brand->addChild(logo);

    auto brandName = makeText(
            "Koda",
            18.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    brandName->setFlexGrow(1.0f);
    brand->addChild(brandName);

    auto promptProfiles = makeIconButton(
            "icon_smart_toy.png",
            32.0f,
            17.0f,
            0x00000000,
            theme::kHover,
            0x00000000,
            8.0f);
    promptProfiles->setOnClick(
            [weak = weak_from_this()](LFButton*) {
                if (auto self = weak.lock()) {
                    self->showPromptProfiles();
                }
            });
    brand->addChild(promptProfiles);

    auto settingsButton = makeIconButton(
            "icon_settings.png",
            32.0f,
            17.0f,
            0x00000000,
            theme::kHover,
            0x00000000,
            8.0f);
    settingsButton->setOnClick([weak = weak_from_this()](LFButton*) {
        if (auto self = weak.lock()) self->showSettings();
    });
    brand->addChild(settingsButton);

    auto newSessionWrap = LFLinear::createVertical();
    newSessionWrap->matchParentWidth();
    newSessionWrap->wrapContentHeight();
    newSessionWrap->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    newSessionWrap->setPadding(LFLayoutEdge::Top, 10.0f);
    newSessionWrap->setPadding(LFLayoutEdge::Bottom, 12.0f);
    m_sidebarHost->addChild(newSessionWrap);

    auto newSession = LFButton::create();
    newSession->matchParentWidth();
    newSession->setHeight(42.0f);
    newSession->setBackgroundColor(
            LFButtonState::Normal,
            theme::kAccentSoft);
    newSession->setBackgroundColor(
            LFButtonState::Pressed,
            theme::kBorderStrong);
    newSession->setBackgroundColor(
            LFButtonState::Disabled,
            theme::kHover);
    newSession->setBorder(0.0f, theme::kBorder);
    newSession->setBorderRadius(10.0f);
    newSession->setClickEffect(LFClickEffect::None);
    auto newSessionContent = LFLinear::createHorizontal();
    newSessionContent->matchParentWidth();
    newSessionContent->matchParentHeight();
    newSessionContent->setGravity(LFAlignment::Center, LFAlignment::Center);
    newSessionContent->setSpacing(7.0f);
    newSessionContent->addChild(makeIcon("icon_add.png", 17.0f));
    newSessionContent->addChild(makeText(
            "新会话",
            13.5f,
            theme::kText,
            LFFontWeight::Medium));
    newSession->addChild(newSessionContent, LFBoxAlign::MatchParent);
    newSession->matchParentWidth();
    newSession->setOnClick([store = m_store](LFButton*) {
        store->startNewSession();
    });
    if (!m_store->activeWorkspace()) newSession->setEnabled(false);
    newSessionWrap->addChild(newSession);

    auto sectionHeader = LFLinear::createHorizontal();
    sectionHeader->matchParentWidth();
    sectionHeader->setHeight(32.0f);
    sectionHeader->setPadding(LFLayoutEdge::Horizontal, 20.0f);
    sectionHeader->setGravity(LFAlignment::Start, LFAlignment::Center);
    m_sidebarHost->addChild(sectionHeader);

    auto sectionTitle = makeText(
            "工作区",
            12.5f,
            theme::kTextDim,
            LFFontWeight::Medium);
    sectionTitle->setFlexGrow(1.0f);
    sectionHeader->addChild(sectionTitle);

    auto addWorkspace = makeIconButton(
            "icon_add.png",
            30.0f,
            16.0f,
            0x00000000,
            theme::kHover,
            0x00000000,
            8.0f);
    addWorkspace->setOnClick([weak = weak_from_this()](LFButton*) {
        if (auto self = weak.lock()) self->showSettings();
    });
    sectionHeader->addChild(addWorkspace);

    m_sidebarScroll = LFScrollView::createVertical();
    m_sidebarScroll->setFlexGrow(1.0f);
    m_sidebarScroll->setFlexShrink(1.0f);
    m_sidebarScroll->matchParentWidth();
    m_sidebarScroll->setBounces(true);
    m_sidebarHost->addChild(m_sidebarScroll);

    m_sidebarContent = LFLinear::createVertical();
    m_sidebarContent->matchParentWidth();
    m_sidebarContent->wrapContentHeight();
    m_sidebarContent->setPadding(LFLayoutEdge::Horizontal, 10.0f);
    m_sidebarContent->setPadding(LFLayoutEdge::Bottom, 14.0f);
    m_sidebarScroll->addChild(m_sidebarContent);

    if (m_store->loading() && m_store->workspaces().empty()) {
        auto loading = makeBlockText(
                "正在读取工作区…",
                12.5f,
                theme::kTextFaint);
        loading->setPadding(LFLayoutEdge::All, 10.0f);
        m_sidebarContent->addChild(loading);
        return;
    }

    if (m_store->workspaces().empty()) {
        auto empty = makeBlockText(
                "还没有工作区。\n点击右上角按钮添加。",
                12.5f,
                theme::kTextFaint);
        empty->setPadding(LFLayoutEdge::All, 10.0f);
        m_sidebarContent->addChild(empty);
        return;
    }

    for (const Workspace& workspace : m_store->workspaces()) {
        m_sidebarContent->addChild(createWorkspaceRow(workspace));
    }
}

LFNode::Ptr KodaClientPage::createWorkspaceRow(const Workspace& workspace) {
    auto group = LFLinear::createVertical();
    group->matchParentWidth();
    group->wrapContentHeight();
    group->setMargin(LFLayoutEdge::Bottom, 8.0f);

    const bool active = workspace.id == m_store->activeWorkspaceID();
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->setHeight(38.0f);
    row->setPadding(LFLayoutEdge::Horizontal, 10.0f);
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setSpacing(7.0f);
    row->setBorderRadius(10.0f);
    setRowHover(
            row,
            active ? theme::kHover : 0x00000000,
            theme::kHover);
    row->setOnTap([store = m_store, id = workspace.id](const LFPoint&) {
        store->selectWorkspace(id);
    });
    group->addChild(row);

    row->addChild(makeIcon("icon_folder.png", 16.0f));

    auto name = makeText(
            workspace.name,
            13.5f,
            active ? theme::kText : theme::kTextDim,
            active ? LFFontWeight::SemiBold : LFFontWeight::Regular);
    name->setFlexShrink(1.0f);
    name->setMaxLines(1);
    row->addChild(name);

    auto path = makeText(
            "(" +
                    (m_mobile
                            ? std::string("应用内项目")
                            : compactDirectory(workspace.directory)) +
                    ")",
            11.0f,
            theme::kTextFaint);
    path->setFlexShrink(1.0f);
    path->setMaxLines(1);
    row->addChild(path);

    for (const Session& session : m_store->sessions()) {
        if (session.directory == workspace.directory) {
            group->addChild(createSessionRow(session));
        }
    }

    return group;
}

LFNode::Ptr KodaClientPage::createSessionRow(const Session& session) {
    const bool active = session.id == m_store->currentSessionID();
    if (m_mobile) {
        auto card = LFLinear::createVertical();
        card->matchParentWidth();
        card->setHeight(68.0f);
        card->setPadding(LFLayoutEdge::Horizontal, 12.0f);
        card->setPadding(LFLayoutEdge::Vertical, 10.0f);
        card->setSpacing(5.0f);
        card->setBackgroundColor(active ? theme::kHover : theme::kPanel);
        card->setBorder(
                1.0f,
                active ? theme::kBorderStrong : theme::kBorder);
        card->setBorderRadius(10.0f);
        card->setOnTap([store = m_store, id = session.id](const LFPoint&) {
            store->selectSession(id);
        });
        card->setOnHoverChange(
                [weakCard = std::weak_ptr<LFLinear>(card),
                 active](bool hovered) {
                    if (auto target = weakCard.lock()) {
                        target->setBackgroundColor(
                                hovered || active
                                        ? theme::kHover
                                        : theme::kPanel);
                    }
                });

        auto top = LFLinear::createHorizontal();
        top->matchParentWidth();
        top->wrapContentHeight();
        top->setGravity(LFAlignment::Start, LFAlignment::Center);
        top->setSpacing(8.0f);
        card->addChild(top);

        auto title = makeText(
                truncatedText(session.title, 24),
                14.0f,
                theme::kText,
                LFFontWeight::SemiBold);
        title->setFlexGrow(1.0f);
        title->setFlexShrink(1.0f);
        title->setMaxLines(1);
        top->addChild(title);

        const std::string time = relativeTime(
                session.updatedAt > 0 ? session.updatedAt : session.createdAt);
        if (!time.empty()) {
            top->addChild(makeText(
                    time,
                    10.5f,
                    theme::kTextFaint,
                    LFFontWeight::Medium));
        }

        std::string model = session.model;
        if (model.empty() && session.modelConfigID) {
            for (const ModelConfigSummary& config : m_store->modelConfigs()) {
                if (config.id == *session.modelConfigID) {
                    model = config.name.empty() ? config.model : config.name;
                    break;
                }
            }
        }
        std::string detail = "上下文 " + formatTokens(session.usage.total());
        if (!model.empty()) detail += " · " + model;
        auto metadata = makeBlockText(
                detail,
                11.5f,
                theme::kTextDim);
        metadata->setMaxLines(1);
        card->addChild(metadata);
        return card;
    }

    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->setHeight(34.0f);
    row->setPadding(
            LFLayoutEdge::Left,
            m_mobile ? 12.0f : 34.0f);
    row->setPadding(LFLayoutEdge::Right, 10.0f);
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setSpacing(6.0f);
    row->setBorderRadius(9.0f);
    row->setMargin(LFLayoutEdge::Top, 2.0f);
    setRowHover(
            row,
            active ? theme::kHover : 0x00000000,
            theme::kHover);
    row->setOnTap([store = m_store, id = session.id](const LFPoint&) {
        store->selectSession(id);
    });

    auto title = makeText(
            truncatedText(session.title, 18),
            13.0f,
            active ? theme::kText : theme::kTextDim,
            active ? LFFontWeight::Medium : LFFontWeight::Regular);
    title->setFlexGrow(1.0f);
    title->setFlexShrink(1.0f);
    title->setMaxLines(1);
    row->addChild(title);

    if (session.pinnedAt) {
        row->addChild(makeText(
                "已置顶",
                10.5f,
                theme::kTextFaint));
    }
    return row;
}

void KodaClientPage::refreshHeader() {
    clearChildren(m_headerHost);
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->setHeight(theme::kHeaderHeight - kHairlineHeight);
    row->setPadding(
            LFLayoutEdge::Horizontal,
            m_mobile ? 16.0f : 24.0f);
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setSpacing(8.0f);
    row->setBackgroundColor(theme::kPanel);
    m_headerHost->addChild(row);

    auto divider = LFBox::create();
    divider->matchParentWidth();
    divider->setHeight(kHairlineHeight);
    divider->setBackgroundColor(theme::kBorder);
    m_headerHost->addChild(divider);

    const Session* session = m_store->currentSession();

    if (m_mobile) {
        auto menu = makeIconButton(
                "icon_menu.png",
                36.0f,
                19.0f,
                theme::kHover,
                theme::kBorder,
                theme::kBorder,
                9.0f);
        menu->setOnClick([weak = weak_from_this()](LFButton*) {
            if (auto self = weak.lock()) self->showMobileNavigation();
        });
        row->addChild(menu);
    }

    auto title = makeText(
            session
                    ? truncatedText(session->title, 34)
                    : "新会话",
            15.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    title->setFlexGrow(1.0f);
    title->setFlexShrink(1.0f);
    title->setMaxLines(1);
    row->addChild(title);

    if (m_mobile) {
        auto addSession = makeIconButton(
                "icon_add.png",
                36.0f,
                18.0f,
                theme::kPanel,
                theme::kHover,
                theme::kBorder,
                9.0f);
        addSession->setEnabled(m_store->activeWorkspace() != nullptr);
        addSession->setOnClick([store = m_store](LFButton*) {
            store->startNewSession();
        });
        row->addChild(addSession);

        auto settings = makeIconButton(
                "icon_settings.png",
                36.0f,
                19.0f,
                theme::kPanel,
                theme::kHover,
                theme::kBorder,
                9.0f);
        settings->setOnClick([weak = weak_from_this()](LFButton*) {
            if (auto self = weak.lock()) self->showSettings();
        });
        row->addChild(settings);
    }

    if (session) {
        auto actions = makeIconButton(
                "icon_more_horiz.png",
                36.0f,
                19.0f,
                m_mobile ? theme::kPanel : 0x00000000,
                theme::kHover,
                m_mobile ? theme::kBorder : 0x00000000,
                9.0f);
        actions->setOnClick([weak = weak_from_this()](LFButton*) {
            if (auto self = weak.lock()) self->showSessionActions();
        });
        row->addChild(actions);
    }
}

void KodaClientPage::refreshThread() {
    if (m_scrollSessionID != m_store->currentSessionID()) {
        m_scrollSessionID = m_store->currentSessionID();
        m_threadPinnedToBottom = true;
    } else if (m_threadScroll &&
               !m_threadContent->getChildren().empty()) {
        m_threadPinnedToBottom =
                m_threadScroll->getDistanceFromBottom() < 96.0f;
    }
    const bool emptyConversation =
            !m_store->loading() &&
            !m_store->loadingConversation() &&
            m_store->activeWorkspace() != nullptr &&
            m_store->messages().empty();
    m_topFiller->setDisplay(
            emptyConversation ? LFDisplay::Flex : LFDisplay::None);
    m_topFiller->setVisible(emptyConversation);
    m_bottomFiller->setDisplay(
            emptyConversation ? LFDisplay::Flex : LFDisplay::None);
    m_bottomFiller->setVisible(emptyConversation);
    m_emptyLanding->setDisplay(
            emptyConversation ? LFDisplay::Flex : LFDisplay::None);
    m_emptyLanding->setVisible(emptyConversation);
    m_threadScroll->setDisplay(
            emptyConversation ? LFDisplay::None : LFDisplay::Flex);
    m_threadScroll->setVisible(!emptyConversation);
    m_threadScroll->setFlexGrow(emptyConversation ? 0.0f : 1.0f);

    if (m_store->loading()) {
        clearMessageViews();
        auto loading = makeBlockText(
                "正在启动 Koda Server…",
                15.0f,
                theme::kTextDim);
        loading->setTextHAlign(LFTextHAlign::Center);
        loading->setMargin(LFLayoutEdge::Top, 72.0f);
        m_threadContent->addChild(loading);
        scheduleThreadScrollToBottom();
        return;
    }

    if (!m_store->activeWorkspace()) {
        clearMessageViews();
        auto title = makeBlockText(
                "还没有工作区",
                26.0f,
                theme::kText,
                LFFontWeight::SemiBold);
        title->setTextHAlign(LFTextHAlign::Center);
        title->setMargin(LFLayoutEdge::Top, 80.0f);
        m_threadContent->addChild(title);

        auto hint = makeBlockText(
                "请先在设置中添加一个工作区。",
                14.0f,
                theme::kTextDim);
        hint->setTextHAlign(LFTextHAlign::Center);
        hint->setMargin(LFLayoutEdge::Top, 10.0f);
        m_threadContent->addChild(hint);

        auto button = makeButton(
                "添加工作区",
                36.0f,
                theme::kPanel,
                theme::kText);
        button->setWidth(136.0f);
        button->setAlignSelf(LFAlign::Center);
        button->setMargin(LFLayoutEdge::Top, 20.0f);
        button->setOnClick([weak = weak_from_this()](LFButton*) {
            if (auto self = weak.lock()) self->showSettings();
        });
        m_threadContent->addChild(button);
        return;
    }

    if (m_store->loadingConversation()) {
        clearMessageViews();
        auto loading = makeBlockText(
                "正在加载会话…",
                14.0f,
                theme::kTextDim);
        loading->setTextHAlign(LFTextHAlign::Center);
        loading->setMargin(LFLayoutEdge::Top, 70.0f);
        m_threadContent->addChild(loading);
        return;
    }

    if (m_store->messages().empty()) {
        clearMessageViews();
        return;
    }

    const std::string sessionID = m_store->currentSessionID();
    const ConversationInvalidation invalidation =
            m_store->takeConversationInvalidation();
    const std::unordered_set<std::string> dirtyMessageIDs(
            invalidation.messageIDs.begin(),
            invalidation.messageIDs.end());
    const bool rebuildAll =
            invalidation.full ||
            m_messageViewSessionID != sessionID ||
            m_messageViews.empty();

    if (rebuildAll) {
        clearMessageViews();
    }

    std::vector<std::string> messageIDs;
    std::vector<LFNode::Ptr> messageViews;
    messageIDs.reserve(m_store->messages().size());
    messageViews.reserve(m_store->messages().size());

    for (const Message& message : m_store->messages()) {
        auto existing = m_messageViews.find(message.id);
        if (existing == m_messageViews.end()) {
            existing = m_messageViews.emplace(
                    message.id,
                    createMessageViewState(message)).first;
        } else if (
                dirtyMessageIDs.find(message.id) != dirtyMessageIDs.end()) {
            updateMessageViewState(existing->second, message);
        }
        messageIDs.push_back(message.id);
        messageViews.push_back(existing->second.root);
    }

    const std::unordered_set<std::string> activeMessageIDs(
            messageIDs.begin(),
            messageIDs.end());
    for (auto it = m_messageViews.begin(); it != m_messageViews.end();) {
        if (activeMessageIDs.find(it->first) != activeMessageIDs.end()) {
            ++it;
            continue;
        }
        it = m_messageViews.erase(it);
    }
    m_messageViewSessionID = sessionID;

    if (rebuildAll || m_renderedMessageIDs != messageIDs) {
        clearChildren(m_threadContent);
        for (const LFNode::Ptr& view : messageViews) {
            m_threadContent->addChild(view);
        }
    } else {
        for (size_t index = 0; index < messageViews.size(); ++index) {
            const auto& children = m_threadContent->getChildren();
            if (index < children.size() &&
                children[index] == messageViews[index]) {
                continue;
            }
            if (index < children.size()) {
                m_threadContent->removeChild(children[index]);
            }
            if (messageViews[index]->getParent() != m_threadContent.get()) {
                m_threadContent->insertChild(messageViews[index], index);
            }
        }
    }
    m_renderedMessageIDs = std::move(messageIDs);
    scheduleThreadScrollToBottom();
}

void KodaClientPage::clearMessageViews() {
    if (m_threadContent) {
        clearChildren(m_threadContent);
    }
    m_messageViews.clear();
    m_renderedMessageIDs.clear();
    m_messageViewSessionID.clear();
}

KodaClientPage::MessageViewState KodaClientPage::createMessageViewState(
        const Message& message) {
    MessageViewState state;
    if (message.role == "user") {
        auto group = LFLinear::createVertical();
        group->matchParentWidth();
        group->wrapContentHeight();
        group->setGravity(LFAlignment::Start, LFAlignment::End);
        group->setSpacing(8.0f);
        group->setMargin(LFLayoutEdge::Bottom, 16.0f);

        auto imageRow = LFLinear::createHorizontal();
        imageRow->matchParentWidth();
        imageRow->wrapContentHeight();
        imageRow->setGravity(LFAlignment::End, LFAlignment::Start);
        imageRow->setSpacing(8.0f);
        imageRow->setRowSpacing(8.0f);
        imageRow->setFlexWrap(LFWrap::Wrap);

        auto bubble = LFLinear::createVertical();
        bubble->wrapContentWidth();
        bubble->setMaxWidth(520.0f);
        bubble->wrapContentHeight();
        bubble->setPadding(LFLayoutEdge::Horizontal, 15.0f);
        bubble->setPadding(LFLayoutEdge::Vertical, 9.0f);
        bubble->setSpacing(6.0f);
        bubble->setBackgroundColor(kUserBubble);
        bubble->setBorder(1.0f, theme::kBorder);
        bubble->setBorderRadius(18.0f);

        bool hasImages = false;
        bool hasText = false;
        for (const Content& content : message.content) {
            if (content.type == "text" && !content.text.empty()) {
                auto text = makeText(
                        content.text,
                        14.0f,
                        theme::kText);
                text->setMaxWidth(480.0f);
                bubble->addChild(text);
                hasText = true;
            } else {
                hasImages = true;
                const float imageSize = m_mobile ? 80.0f : 96.0f;
                constexpr float imageRadius = 12.0f;
                constexpr float imageBorderWidth = 1.0f;
                auto imageBox = LFBox::create();
                imageBox->setWidth(imageSize);
                imageBox->setHeight(imageSize);
                imageBox->setBackgroundColor(theme::kHover);
                imageBox->setBorder(imageBorderWidth, theme::kBorder);
                imageBox->setBorderRadius(imageRadius);
                imageBox->setMasksToBounds(true);

                const std::string previewPath =
                        m_store->previewPathForContentJson(content.rawJson);
                if (!previewPath.empty()) {
                    auto image = std::make_shared<LFImage>();
                    image->setSrc(previewPath);
                    image->setFit(LFImageFit::Cover);
                    image->matchParentWidth();
                    image->matchParentHeight();
                    image->setBorderRadius(
                            std::max(0.0f, imageRadius - imageBorderWidth));
                    imageBox->addChild(image, LFBoxAlign::MatchParent);
                } else {
                    auto placeholder = makeBlockText(
                            "图片",
                            12.0f,
                            theme::kTextFaint);
                    placeholder->setTextHAlign(LFTextHAlign::Center);
                    imageBox->addChild(placeholder, LFBoxAlign::Center);
                }
                imageRow->addChild(imageBox);
            }
        }
        if (hasImages) {
            group->addChild(imageRow);
        }
        if (hasText) {
            group->addChild(bubble);
        }
        state.root = group;
        return state;
    }

    if (message.role != "assistant") {
        auto hidden = LFBox::create();
        hidden->setDisplay(LFDisplay::None);
        state.root = hidden;
        return state;
    }

    state.assistant = true;
    auto messageView = LFLinear::createVertical();
    messageView->matchParentWidth();
    messageView->wrapContentHeight();
    messageView->setSpacing(kAssistantPartSpacing);
    messageView->setMargin(LFLayoutEdge::Bottom, 18.0f);
    state.root = messageView;

    for (size_t index = 0; index < message.parts.size(); ++index) {
        const Part& part = message.parts[index];
        auto partState = createAssistantPartState(
                message.parts[index],
                message.id + ":" + std::to_string(index));
        messageView->addChild(partState.view);
        state.parts.push_back(std::move(partState));
        if (part.type == "text" && !part.text.empty()) {
            if (index > 0) {
                state.parts.back().view->setMargin(
                        LFLayoutEdge::Top,
                        -kMarkdownTopOpticalInset);
            }
            if (index + 1 < message.parts.size()) {
                state.parts.back().view->setMargin(
                        LFLayoutEdge::Bottom,
                        -kMarkdownBottomOpticalInset);
            }
        }
    }
    if (!message.error.empty()) {
        state.errorView = makeBlockText(
                message.error,
                13.0f,
                theme::kDanger);
        messageView->addChild(state.errorView);
    }
    if (!message.completedAt && m_store->running()) {
        state.generatingView = makeBlockText(
                "正在生成…",
                11.5f,
                theme::kTextFaint);
        messageView->addChild(state.generatingView);
    }
    return state;
}

KodaClientPage::PartViewState KodaClientPage::createAssistantPartState(
        const Part& part,
        const std::string& key) {
    PartViewState state;
    state.key = key;
    state.type = part.type;
    state.view = createAssistantPart(part, key, &state.reasoningBody);
    return state;
}

void KodaClientPage::updateMessageViewState(
        MessageViewState& state,
        const Message& message) {
    if (!state.assistant || message.role != "assistant") {
        state = createMessageViewState(message);
        return;
    }

    auto messageView = std::static_pointer_cast<LFLinear>(state.root);
    std::vector<PartViewState> previousParts = std::move(state.parts);
    std::vector<PartViewState> nextParts;
    nextParts.reserve(message.parts.size());

    for (size_t index = 0; index < message.parts.size(); ++index) {
        const Part& part = message.parts[index];
        const std::string key =
                message.id + ":" + std::to_string(index);
        PartViewState existing;
        bool reusable = index < previousParts.size() &&
                previousParts[index].key == key &&
                previousParts[index].type == part.type;

        if (reusable && part.type == "reasoning") {
            if (auto body = previousParts[index].reasoningBody.lock()) {
                body->setText(part.text);
                nextParts.push_back(previousParts[index]);
                continue;
            }
            reusable = false;
        }

        if (index < previousParts.size()) {
            messageView->removeChild(previousParts[index].view);
        }
        existing = createAssistantPartState(part, key);
        messageView->insertChild(
                existing.view,
                static_cast<uint32_t>(index));
        nextParts.push_back(std::move(existing));
    }

    for (size_t index = message.parts.size();
         index < previousParts.size();
         ++index) {
        messageView->removeChild(previousParts[index].view);
    }
    state.parts = std::move(nextParts);

    const bool needsError = !message.error.empty();
    if (needsError) {
        if (!state.errorView) {
            state.errorView = makeBlockText(
                    message.error,
                    13.0f,
                    theme::kDanger);
            messageView->insertChild(
                    state.errorView,
                    static_cast<uint32_t>(state.parts.size()));
        } else {
            state.errorView->setText(message.error);
        }
    } else if (state.errorView) {
        messageView->removeChild(state.errorView);
        state.errorView.reset();
    }

    const bool needsGenerating =
            !message.completedAt && m_store->running();
    if (needsGenerating) {
        if (!state.generatingView) {
            state.generatingView = makeBlockText(
                    "正在生成…",
                    11.5f,
                    theme::kTextFaint);
            messageView->addChild(state.generatingView);
        }
    } else if (state.generatingView) {
        messageView->removeChild(state.generatingView);
        state.generatingView.reset();
    }

    for (size_t index = 0; index < state.parts.size(); ++index) {
        const Part& part = message.parts[index];
        auto& view = state.parts[index].view;
        if (part.type == "text" && !part.text.empty()) {
            view->setMargin(
                    LFLayoutEdge::Top,
                    index > 0 ? -kMarkdownTopOpticalInset : NAN);
            view->setMargin(
                    LFLayoutEdge::Bottom,
                    index + 1 < message.parts.size()
                            ? -kMarkdownBottomOpticalInset
                            : NAN);
        }
    }
}

LFNode::Ptr KodaClientPage::createAssistantPart(
        const Part& part,
        const std::string& key,
        std::weak_ptr<LFText>* reasoningBody) {
    if (part.type == "text") {
        return part.text.empty()
                ? LFBox::create()
                : createMarkdown(part.text);
    }
    if (part.type == "reasoning") {
        return createReasoningCard(part, key, reasoningBody);
    }
    if (part.type == "tool") {
        return createToolCard(part, key);
    }
    if (part.type == "file") {
        return makeBlockText(
                "附件：" +
                        (!part.name.empty()
                                 ? part.name
                                 : (!part.mime.empty()
                                            ? part.mime
                                            : std::string("文件"))),
                12.5f,
                theme::kTextDim);
    }
    return LFBox::create();
}

LFNode::Ptr KodaClientPage::createReasoningCard(
        const Part& part,
        const std::string& key,
        std::weak_ptr<LFText>* reasoningBody) {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setSpacing(4.0f);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->setHeight(kReasoningHeaderHeight);
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    card->addChild(header);

    auto accent = LFBox::create();
    accent->setWidth(2.0f);
    accent->setHeight(kReasoningAccentHeight);
    accent->setBorderRadius(1.0f);
    accent->setBackgroundColor(theme::kBorderStrong);
    header->addChild(accent);

    auto label = makeText(
            "思考过程",
            12.5f,
            theme::kTextDim,
            LFFontWeight::Medium);
    label->setFlexGrow(1.0f);
    header->addChild(label);

    const bool expanded = m_expandedDetailKeys.find(key) !=
            m_expandedDetailKeys.end();
    auto toggle = makeButton(
            expanded ? "收起" : "展开",
            30.0f,
            0x00000000,
            theme::kTextDim);
    toggle->setWidth(56.0f);
    toggle->setBorder(0.0f, 0x00000000);
    toggle->setFontSize(12.0f);
    toggle->setPadding(LFLayoutEdge::Horizontal, 6.0f);
    header->addChild(toggle);

    auto body = makeBlockText(
            part.text,
            12.5f,
            theme::kTextDim);
    if (reasoningBody) *reasoningBody = body;
    body->setPadding(LFLayoutEdge::Horizontal, 10.0f);
    body->setPadding(
            LFLayoutEdge::Bottom,
            kReasoningExpandedBottomPadding);
    body->setVisible(expanded);
    body->setDisplay(expanded ? LFDisplay::Flex : LFDisplay::None);
    card->addChild(body);

    std::weak_ptr<LFLinear> weakCard = card;
    auto updateOpticalSpacing = [weakCard](bool expandedValue) {
        auto card = weakCard.lock();
        if (!card) return;
        const float bottomInset = expandedValue
                ? kReasoningExpandedBottomPadding
                : (kReasoningHeaderHeight - kReasoningAccentHeight) * 0.5f;
        card->setMargin(LFLayoutEdge::Bottom, -bottomInset);
    };
    updateOpticalSpacing(expanded);

    std::weak_ptr<LFNode> weakBody = body;
    std::weak_ptr<LFButton> weakToggle = toggle;
    toggle->setOnClick(
            [weak = weak_from_this(),
             key,
             weakBody,
             weakToggle,
             updateOpticalSpacing](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                auto toggle = weakToggle.lock();
                if (!toggle) return;
                auto body = weakBody.lock();
                if (!body) return;
                const bool next = self->m_expandedDetailKeys.find(key) ==
                        self->m_expandedDetailKeys.end();
                if (next) {
                    self->m_expandedDetailKeys.insert(key);
                } else {
                    self->m_expandedDetailKeys.erase(key);
                }
                body->setVisible(next);
                body->setDisplay(next ? LFDisplay::Flex : LFDisplay::None);
                updateOpticalSpacing(next);
                toggle->setText(next ? "收起" : "展开");
            });
    return card;
}

LFNode::Ptr KodaClientPage::createToolCard(
        const Part& part,
        const std::string& key) {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setBackgroundColor(theme::kBackground);
    card->setBorder(1.0f, theme::kBorder);
    card->setBorderRadius(12.0f);
    card->setMasksToBounds(true);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->setHeight(42.0f);
    header->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    card->addChild(header);

    const bool pending = part.toolState.status == "pending";
    const bool error = part.toolState.status == "error";

    const std::string status = pending
            ? "执行中"
            : (error ? "失败" : "成功");
    header->addChild(makeText(
            status,
            11.5f,
            pending
                    ? theme::kTextDim
                    : (error ? theme::kDanger : theme::kSuccess),
            LFFontWeight::Medium));

    auto name = makeText(
            part.name.empty() ? "未知工具" : part.name,
            12.5f,
            theme::kText,
            LFFontWeight::SemiBold);
    name->setFlexShrink(0.0f);
    name->setMaxLines(1);
    header->addChild(name);

    auto summary = makeText(
            part.inputJson.empty()
                    ? "无输入参数"
                    : truncatedText(part.inputJson, 64),
            11.0f,
            theme::kTextFaint);
    summary->setFlexGrow(1.0f);
    summary->setFlexShrink(1.0f);
    summary->setMaxLines(1);
    header->addChild(summary);

    const bool expanded = m_expandedDetailKeys.find(key) !=
            m_expandedDetailKeys.end();
    auto toggle = makeButton(
            expanded ? "收起" : "展开",
            30.0f,
            0x00000000,
            theme::kTextDim);
    toggle->setWidth(56.0f);
    toggle->setBorder(0.0f, 0x00000000);
    toggle->setFontSize(12.0f);
    toggle->setPadding(LFLayoutEdge::Horizontal, 6.0f);
    header->addChild(toggle);

    auto body = LFLinear::createVertical();
    body->matchParentWidth();
    body->wrapContentHeight();
    body->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    body->setPadding(LFLayoutEdge::Bottom, 11.0f);
    body->setVisible(expanded);
    body->setDisplay(expanded ? LFDisplay::Flex : LFDisplay::None);

    auto fullInput = makeBlockText(
            part.inputJson.empty() ? "无输入参数" : "输入：" + part.inputJson,
            11.5f,
            theme::kTextFaint);
    fullInput->setMaxLines(3);
    body->addChild(fullInput);

    auto output = makeBlockText(
            toolOutputText(part.toolState),
            11.5f,
            error ? theme::kDanger : theme::kTextDim);
    body->addChild(output);
    if (!part.toolState.outputPaths.empty()) {
        std::string paths = "输出路径：";
        for (size_t index = 0; index < part.toolState.outputPaths.size(); ++index) {
            if (index > 0) paths += "、";
            paths += part.toolState.outputPaths[index];
        }
        body->addChild(makeBlockText(paths, 11.0f, theme::kTextFaint));
    }
    if (!part.toolState.changedPaths.empty()) {
        std::string paths = "修改文件：";
        for (size_t index = 0; index < part.toolState.changedPaths.size(); ++index) {
            if (index > 0) paths += "、";
            paths += part.toolState.changedPaths[index];
        }
        body->addChild(makeBlockText(paths, 11.0f, theme::kTextFaint));
    }
    card->addChild(body);

    header->setOnHoverChange([weakHeader = std::weak_ptr<LFNode>(header)](bool hovered) {
        if (auto target = weakHeader.lock()) {
            target->setBackgroundColor(
                    hovered ? theme::kHover : 0x00000000);
        }
    });
    std::weak_ptr<LFButton> weakToggle = toggle;
    toggle->setOnClick(
            [weak = weak_from_this(),
             key,
             body,
             weakToggle](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                auto toggle = weakToggle.lock();
                if (!toggle) return;
                const bool next = self->m_expandedDetailKeys.find(key) ==
                        self->m_expandedDetailKeys.end();
                if (next) {
                    self->m_expandedDetailKeys.insert(key);
                } else {
                    self->m_expandedDetailKeys.erase(key);
                }
                body->setVisible(next);
                body->setDisplay(next ? LFDisplay::Flex : LFDisplay::None);
                toggle->setText(next ? "收起" : "展开");
            });
    return card;
}

void KodaClientPage::refreshInteractions() {
    clearChildren(m_interactionHost);
    clearChildren(m_taskHost);
    bool hasTaskContent = false;
    bool hasInteractionContent = false;
    const bool hasQuestions = !m_store->questions().empty();

    const Session* session = m_store->currentSession();
    if (m_taskExpansionSessionID != m_store->currentSessionID()) {
        m_taskExpansionSessionID = m_store->currentSessionID();
        m_taskExpanded = true;
        m_expandedDetailKeys.clear();
    }
    if (!m_mobile &&
        !hasQuestions &&
        (m_store->task() ||
         (session && !session->todos.empty())) &&
        m_store->currentSessionID().size() > 0) {
        LFNode::Ptr task = createTaskCard();
        if (task) {
            m_taskHost->addChild(task);
            hasTaskContent = true;
        }
    }

    for (const PermissionRequest& request : m_store->permissions()) {
        m_interactionHost->addChild(createPermissionCard(request));
        hasInteractionContent = true;
    }
    for (const QuestionRequest& request : m_store->questions()) {
        m_interactionHost->addChild(createQuestionCard(request));
        hasInteractionContent = true;
    }

    m_taskHost->setDisplay(
            hasTaskContent ? LFDisplay::Flex : LFDisplay::None);
    m_taskHost->setVisible(hasTaskContent);
    m_interactionHost->setDisplay(
            hasInteractionContent ? LFDisplay::Flex : LFDisplay::None);
    m_interactionHost->setVisible(hasInteractionContent);
    m_interactionScroll->setDisplay(
            hasInteractionContent ? LFDisplay::Flex : LFDisplay::None);
    m_interactionScroll->setVisible(hasInteractionContent);
    m_composerHost->setDisplay(
            hasQuestions ? LFDisplay::None : LFDisplay::Flex);
    m_composerHost->setVisible(!hasQuestions);
}

LFNode::Ptr KodaClientPage::createTaskCard() {
    const Session* session = m_store->currentSession();
    const std::optional<TaskState>& task = m_store->task();

    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    card->setPadding(LFLayoutEdge::Top, 8.0f);
    card->setPadding(LFLayoutEdge::Bottom, 12.0f);
    card->setSpacing(8.0f);
    card->setBackgroundColor(theme::kPanel);
    card->setBorder(
            1.0f,
            task && task->outcome &&
                            task->outcome->status == "success"
                    ? 0xFFCCE8D4
                    : theme::kBorderStrong);
    card->setBorderRadius(12.0f);
    card->setMargin(LFLayoutEdge::Bottom, 10.0f);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->wrapContentHeight();
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    card->addChild(header);

    auto heading = makeText(
            "任务进度",
            12.5f,
            theme::kText,
            LFFontWeight::SemiBold);
    header->addChild(heading);

    if (task) {
        if (!task->phase.empty()) {
            header->addChild(makeText(
                    taskPhaseLabel(task->phase),
                    11.0f,
                    theme::kTextDim));
        }
        auto spacer = LFBox::create();
        spacer->setFlexGrow(1.0f);
        spacer->setMinWidth(1.0f);
        header->addChild(spacer);
        const long long checkpointSteps =
                task->budget.checkpointSteps > 0
                ? task->budget.checkpointSteps
                : task->budget.totalSteps;
        header->addChild(makeText(
                std::to_string(task->budget.usedSteps) +
                        " / " +
                        std::to_string(checkpointSteps),
                11.0f,
                theme::kTextFaint));
    } else {
        auto spacer = LFBox::create();
        spacer->setFlexGrow(1.0f);
        spacer->setMinWidth(1.0f);
        header->addChild(spacer);
    }

    auto toggle = makeButton(
            m_taskExpanded ? "收起" : "展开",
            28.0f,
            0x00000000,
            theme::kTextDim);
    toggle->setWidth(52.0f);
    toggle->setBorder(0.0f, 0x00000000);
    toggle->setFontSize(11.5f);
    toggle->setPadding(LFLayoutEdge::Horizontal, 6.0f);
    std::weak_ptr<LFButton> weakToggle = toggle;
    toggle->setOnClick(
            [weak = weak_from_this(), weakToggle](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                auto toggle = weakToggle.lock();
                if (!toggle) return;
                self->m_taskExpanded = !self->m_taskExpanded;
                toggle->setText(
                        self->m_taskExpanded ? "收起" : "展开");
                self->refreshInteractions();
            });
    header->addChild(toggle);

    if (!m_taskExpanded) return card;

    if (session && !session->todos.empty()) {
        const size_t visibleTodos = std::min<size_t>(
                session->todos.size(),
                6);
        for (size_t todoIndex = 0;
             todoIndex < visibleTodos;
             ++todoIndex) {
            const Todo& todo = session->todos[todoIndex];
            std::string marker = "待处理";
            if (todo.status == "completed") marker = "已完成";
            else if (todo.status == "in_progress") marker = "进行中";
            card->addChild(makeBlockText(
                    marker + "：" +
                            truncatedText(todo.content, 180),
                    11.5f,
                    todo.status == "completed"
                            ? theme::kTextFaint
                            : theme::kTextDim));
        }
        if (session->todos.size() > visibleTodos) {
            card->addChild(makeBlockText(
                    "另有 " +
                            std::to_string(
                                    session->todos.size() -
                                    visibleTodos) +
                            " 项待办",
                    11.0f,
                    theme::kTextFaint));
        }
    }

    if (task) {
        std::string metadata =
                "修改文件 " +
                std::to_string(task->changedPaths.size()) +
                " 个 · 累计步骤 " +
                std::to_string(task->budget.totalSteps);
        if (task->outcome) {
            metadata += " · " + taskOutcomeLabel(task->outcome->status);
        }
        card->addChild(makeBlockText(
                metadata,
                11.0f,
                theme::kTextFaint));

        if (!task->changedPaths.empty()) {
            std::string paths;
            const size_t visible = std::min<size_t>(
                    task->changedPaths.size(),
                    5);
            for (size_t index = 0; index < visible; ++index) {
                if (index > 0) paths += "、";
                paths += truncatedText(
                        task->changedPaths[index],
                        120);
            }
            if (task->changedPaths.size() > visible) {
                paths += " 等 " +
                        std::to_string(task->changedPaths.size()) +
                        " 个文件";
            }
            card->addChild(makeBlockText(
                    "修改：" + paths,
                    10.5f,
                    theme::kTextFaint));
        }

        if (task->outcome && !task->outcome->remaining.empty()) {
            std::string remaining;
            for (size_t index = 0;
                 index < task->outcome->remaining.size();
                 ++index) {
                if (index > 0) remaining += "；";
                remaining += task->outcome->remaining[index];
            }
            card->addChild(makeBlockText(
                    "剩余：" + remaining,
                    11.0f,
                    theme::kWarning));
        }
    }
    return card;
}

LFNode::Ptr KodaClientPage::createPermissionCard(
        const PermissionRequest& request) {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    card->setPadding(LFLayoutEdge::Vertical, 14.0f);
    card->setSpacing(7.0f);
    card->setBackgroundColor(theme::kBackground);
    card->setBorder(1.0f, theme::kBorderStrong);
    card->setBorderRadius(11.0f);
    card->setMargin(LFLayoutEdge::Bottom, 10.0f);

    card->addChild(makeBlockText(
            "需要你的授权",
            14.0f,
            theme::kText,
            LFFontWeight::SemiBold));
    card->addChild(makeBlockText(
            request.action,
            12.5f,
            theme::kTextDim));

    for (const std::string& resource : request.resources) {
        auto resourceBox = LFBox::create();
        resourceBox->matchParentWidth();
        resourceBox->wrapContentHeight();
        resourceBox->setPadding(LFLayoutEdge::Horizontal, 7.0f);
        resourceBox->setPadding(LFLayoutEdge::Vertical, 4.0f);
        resourceBox->setBackgroundColor(theme::kCodeBackground);
        resourceBox->setBorderRadius(5.0f);
        resourceBox->addChild(makeBlockText(
                resource,
                11.5f,
                theme::kTextDim));
        card->addChild(resourceBox);
    }

    auto actions = LFLinear::createHorizontal();
    actions->matchParentWidth();
    actions->wrapContentHeight();
    actions->setGravity(LFAlignment::End, LFAlignment::Center);
    actions->setSpacing(8.0f);
    card->addChild(actions);

    auto allowOnce = makeButton("仅本次允许");
    allowOnce->setWidth(112.0f);
    allowOnce->setOnClick(
            [store = m_store, id = request.id](LFButton*) {
                store->replyPermission(id, "once");
            });
    actions->addChild(allowOnce);

    if (!request.save.empty()) {
        auto always = makeButton("总是允许");
        always->setWidth(96.0f);
        always->setOnClick(
                [store = m_store, id = request.id](LFButton*) {
                    store->replyPermission(id, "always");
                });
        actions->addChild(always);
    }

    auto reject = makeButton(
            "拒绝",
            36.0f,
            theme::kBackground,
            theme::kDanger);
    reject->setBorder(1.0f, 0xFFF0CFCF);
    reject->setWidth(72.0f);
    reject->setOnClick(
            [store = m_store, id = request.id](LFButton*) {
                store->replyPermission(id, "reject", "用户拒绝了该操作");
            });
    actions->addChild(reject);
    return card;
}

LFNode::Ptr KodaClientPage::createQuestionCard(
        const QuestionRequest& request) {
    struct Draft {
        std::vector<std::string> selected;
        std::string custom;
    };

    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    card->setPadding(LFLayoutEdge::Vertical, 14.0f);
    card->setSpacing(10.0f);
    card->setBackgroundColor(theme::kPanel);
    card->setBorder(1.0f, theme::kBorder);
    card->setBorderRadius(11.0f);
    card->setMargin(LFLayoutEdge::Bottom, 10.0f);

    card->addChild(makeBlockText(
            request.source == "checkpoint" ? "执行检查点" : "需要你的确认",
            11.5f,
            kLinkBlue,
            LFFontWeight::SemiBold));
    if (!request.title.empty() && request.title != "需要你的确认") {
        card->addChild(makeBlockText(
                request.title,
                14.0f,
                theme::kText,
                LFFontWeight::SemiBold));
    }

    auto drafts = std::make_shared<std::vector<std::shared_ptr<Draft>>>();
    auto refreshSubmitState =
            std::make_shared<std::function<void()>>();

    for (const Question& question : request.questions) {
        auto draft = std::make_shared<Draft>();
        drafts->push_back(draft);

        auto item = LFLinear::createVertical();
        item->matchParentWidth();
        item->wrapContentHeight();
        item->setSpacing(7.0f);
        item->setMargin(LFLayoutEdge::Top, 2.0f);
        card->addChild(item);

        item->addChild(makeBlockText(
                question.header,
                13.0f,
                theme::kText,
                LFFontWeight::SemiBold));
        item->addChild(makeBlockText(
                question.question,
                13.0f,
                theme::kTextDim));

        std::vector<std::weak_ptr<LFNode>> optionRows;
        for (size_t optionIndex = 0;
             optionIndex < question.options.size();
             ++optionIndex) {
            const QuestionOption& option = question.options[optionIndex];
            auto row = LFLinear::createVertical();
            row->matchParentWidth();
            row->wrapContentHeight();
            row->setPadding(LFLayoutEdge::Horizontal, 10.0f);
            row->setPadding(LFLayoutEdge::Vertical, 7.0f);
            row->setBorder(1.0f, theme::kBorder);
            row->setBorderRadius(8.0f);
            row->setBackgroundColor(0xB3FFFFFF);

            std::string label = option.label;
            if (!option.description.empty()) {
                label += "\n" + option.description;
            }
            auto text = makeBlockText(
                    label,
                    12.5f,
                    theme::kText);
            row->addChild(text);
            optionRows.push_back(row);

            item->addChild(row);
        }

        auto custom = LFInput::create();
        custom->matchParentWidth();
        custom->setHeight(40.0f);
        custom->setFontSize(13.0f);
        custom->setPlaceholder("也可以直接输入其他答案");
        custom->setTextColor(theme::kText);
        custom->setPlaceholderColor(theme::kTextFaint);
        custom->setBackgroundColor(theme::kBackground);
        custom->setBorderRadius(8.0f);
        std::weak_ptr<LFInput> weakCustom = custom;
        custom->setOnChange(
                [draft,
                 multiple = question.multiple,
                 optionRows,
                 refreshSubmitState](
                        const std::string& value) {
                    draft->custom = value;
                    if (!multiple && !trimmed(value).empty()) {
                        draft->selected.clear();
                        for (const auto& weakRow : optionRows) {
                            if (auto row = weakRow.lock()) {
                                row->setBackgroundColor(0xB3FFFFFF);
                                row->setBorder(1.0f, theme::kBorder);
                            }
                        }
                    }
                    if (*refreshSubmitState) (*refreshSubmitState)();
                });
        item->addChild(custom);

        // Rebind option taps to the custom input once it exists.
        for (size_t rowIndex = 0; rowIndex < optionRows.size(); ++rowIndex) {
            const std::string label = question.options[rowIndex].label;
            auto row = optionRows[rowIndex].lock();
            if (!row) continue;
            row->setOnTap(
                    [draft,
                     label,
                     multiple = question.multiple,
                     weakCustom,
                     optionRows,
                     options = question.options,
                     refreshSubmitState](
                            const LFPoint&) {
                        if (multiple) {
                            auto it = std::find(
                                    draft->selected.begin(),
                                    draft->selected.end(),
                                    label);
                            if (it == draft->selected.end()) {
                                draft->selected.push_back(label);
                            } else {
                                draft->selected.erase(it);
                            }
                        } else {
                            draft->selected = {label};
                            draft->custom.clear();
                            if (auto custom = weakCustom.lock()) {
                                custom->setText("");
                            }
                        }
                        for (size_t index = 0;
                             index < optionRows.size();
                             ++index) {
                            const bool selected =
                                    std::find(
                                            draft->selected.begin(),
                                            draft->selected.end(),
                                            options[index].label) !=
                                    draft->selected.end();
                            if (auto row = optionRows[index].lock()) {
                                row->setBackgroundColor(
                                        selected
                                                ? kSelectedOptionBackground
                                                : 0xB3FFFFFF);
                                row->setBorder(
                                        1.0f,
                                        selected
                                                ? theme::kSuccess
                                                : theme::kBorder);
                            }
                        }
                        if (*refreshSubmitState) {
                            (*refreshSubmitState)();
                        }
                    });
        }
    }

    auto errorText = makeBlockText(
            "请回答全部问题",
            11.5f,
            theme::kDanger);
    errorText->setVisible(false);
    errorText->setDisplay(LFDisplay::None);
    card->addChild(errorText);

    auto actions = LFLinear::createHorizontal();
    actions->matchParentWidth();
    actions->wrapContentHeight();
    actions->setGravity(LFAlignment::End, LFAlignment::Center);
    actions->setSpacing(8.0f);
    card->addChild(actions);

    auto stop = makeButton(
            "停止任务",
            36.0f,
            theme::kBackground,
            theme::kDanger);
    stop->setBorder(1.0f, 0xFFF0CFCF);
    stop->setWidth(100.0f);
    stop->setOnClick([store = m_store](LFButton*) {
        store->interrupt();
    });
    actions->addChild(stop);

    auto submit = makeButton(
            "提交回答",
            36.0f,
            theme::kText,
            0xFFFFFFFF);
    submit->setBorder(0.0f, 0x00000000);
    submit->setWidth(100.0f);
    submit->setEnabled(false);
    std::weak_ptr<LFButton> weakSubmit = submit;
    *refreshSubmitState =
            [drafts, questions = request.questions, weakSubmit]() {
                bool allAnswered = true;
                for (size_t index = 0;
                     index < questions.size();
                     ++index) {
                    const Draft& draft = *drafts->at(index);
                    if (draft.selected.empty() &&
                        trimmed(draft.custom).empty()) {
                        allAnswered = false;
                        break;
                    }
                }
                if (auto button = weakSubmit.lock()) {
                    button->setEnabled(allAnswered);
                }
            };
    (*refreshSubmitState)();
    std::weak_ptr<LFButton> weakSubmitForResponse = submit;
    std::weak_ptr<KodaClientStore> weakStore = m_store;
    submit->setOnClick(
            [store = m_store,
             requestID = request.id,
             questions = request.questions,
             drafts,
             errorText,
             weakStore,
             refreshSubmitState,
             weakSubmitForResponse](LFButton*) {
                std::vector<QuestionAnswer> answers;
                for (size_t index = 0; index < questions.size(); ++index) {
                    const auto& draft = *drafts->at(index);
                    const std::string custom = trimmed(draft.custom);
                    if (draft.selected.empty() && custom.empty()) {
                        errorText->setVisible(true);
                        errorText->setDisplay(LFDisplay::Flex);
                        return;
                    }
                    QuestionAnswer answer;
                    answer.questionID = questions[index].id;
                    answer.selected = draft.selected;
                    answer.custom = custom;
                    answers.push_back(std::move(answer));
                }
                errorText->setVisible(false);
                errorText->setDisplay(LFDisplay::None);
                if (auto button = weakSubmitForResponse.lock()) {
                    button->setEnabled(false);
                }
                store->replyQuestion(
                        requestID,
                        answers,
                        [weakStore,
                         refreshSubmitState,
                         errorText](bool ok) {
                            if (ok) return;
                            if (*refreshSubmitState) {
                                (*refreshSubmitState)();
                            }
                            std::string message = "回答提交失败";
                            if (auto store = weakStore.lock()) {
                                if (!store->error().empty()) {
                                    message = store->error();
                                }
                            }
                            errorText->setText(message);
                            errorText->setTextColor(theme::kDanger);
                            errorText->setVisible(true);
                            errorText->setDisplay(LFDisplay::Flex);
                        });
            });
    actions->addChild(submit);
    return card;
}

void KodaClientPage::refreshComposer() {
    if (!m_modelDropdown || !m_profileDropdown || !m_reasoningDropdown) {
        return;
    }
    refreshComposerImages();
    m_updatingDropdowns = true;

    const bool enabled =
            !m_store->configurationLocked() &&
            !m_store->loading();
    const ModelConfigSummary* selectedModel =
            m_store->selectedModelConfig();

    m_modelOptionIDs.clear();
    std::vector<std::string> modelOptions;
    if (m_store->modelConfigs().empty()) {
        m_modelOptionIDs.push_back("");
        modelOptions.push_back("请选择模型配置");
    } else {
        if (m_store->modelConfigID().empty()) {
            m_modelOptionIDs.push_back("");
            modelOptions.push_back("请选择模型配置");
        }
        for (const ModelConfigSummary& config : m_store->modelConfigs()) {
            m_modelOptionIDs.push_back(config.id);
            modelOptions.push_back(config.name.empty() ? config.model : config.name);
        }
        if (!m_store->modelConfigID().empty() &&
            std::find(
                    m_modelOptionIDs.begin(),
                    m_modelOptionIDs.end(),
                    m_store->modelConfigID()) ==
                    m_modelOptionIDs.end()) {
            m_modelOptionIDs.push_back(m_store->modelConfigID());
            modelOptions.push_back("模型配置已丢失");
        }
    }
    m_modelDropdown->setOptions(modelOptions);
    auto modelIt = std::find(
            m_modelOptionIDs.begin(),
            m_modelOptionIDs.end(),
            m_store->modelConfigID());
    m_modelDropdown->setSelectedIndex(
            modelIt == m_modelOptionIDs.end()
                    ? (modelOptions.empty() ? -1 : 0)
                    : static_cast<int>(
                              std::distance(m_modelOptionIDs.begin(), modelIt)),
            false);
    m_modelDropdown->setEnabled(
            enabled &&
            !m_store->modelConfigs().empty());

    m_profileOptionIDs.clear();
    std::vector<std::string> profileOptions;
    if (m_store->promptProfiles().empty()) {
        m_profileOptionIDs.push_back("coding");
        profileOptions.push_back("编程");
    } else {
        for (const PromptProfileSummary& profile : m_store->promptProfiles()) {
            m_profileOptionIDs.push_back(profile.id);
            profileOptions.push_back(profile.name);
        }
        if (!m_store->promptProfileID().empty() &&
            std::find(
                    m_profileOptionIDs.begin(),
                    m_profileOptionIDs.end(),
                    m_store->promptProfileID()) ==
                    m_profileOptionIDs.end()) {
            m_profileOptionIDs.push_back(m_store->promptProfileID());
            profileOptions.push_back("提示配置已丢失");
        }
    }
    if (!m_store->promptProfileID().empty() &&
        std::find(
                m_profileOptionIDs.begin(),
                m_profileOptionIDs.end(),
                m_store->promptProfileID()) ==
                m_profileOptionIDs.end()) {
        m_profileOptionIDs.push_back(m_store->promptProfileID());
        profileOptions.push_back("提示配置已丢失");
    }
    m_profileDropdown->setOptions(profileOptions);
    auto profileIt = std::find(
            m_profileOptionIDs.begin(),
            m_profileOptionIDs.end(),
            m_store->promptProfileID());
    m_profileDropdown->setSelectedIndex(
            profileIt == m_profileOptionIDs.end()
                    ? 0
                    : static_cast<int>(
                              std::distance(m_profileOptionIDs.begin(), profileIt)),
            false);
    m_profileDropdown->setEnabled(enabled);

    m_reasoningOptions.clear();
    std::vector<std::string> efforts;
    if (selectedModel) {
        m_reasoningOptions.push_back("");
        for (const std::string& effort :
             selectedModel->supportedReasoningEfforts) {
            m_reasoningOptions.push_back(effort);
            efforts.push_back(effort);
        }
        if (!m_store->reasoningEffort().empty() &&
            std::find(
                    m_reasoningOptions.begin(),
                    m_reasoningOptions.end(),
                    m_store->reasoningEffort()) ==
                    m_reasoningOptions.end()) {
            m_reasoningOptions.push_back(m_store->reasoningEffort());
            efforts.push_back(m_store->reasoningEffort());
        }
    }
    if (!selectedModel || m_reasoningOptions.size() <= 1) {
        m_reasoningOptions.clear();
        m_reasoningDropdown->setOptions({});
        m_reasoningDropdown->setEnabled(false);
        m_reasoningDropdown->setDisplay(LFDisplay::None);
        m_reasoningDropdown->setVisible(false);
    } else {
        std::vector<std::string> labels;
        labels.push_back("不指定");
        for (const std::string& label : efforts) {
            labels.push_back(label);
        }
        m_reasoningDropdown->setDisplay(LFDisplay::Flex);
        m_reasoningDropdown->setVisible(true);
        m_reasoningDropdown->setOptions(labels);
        auto effortIt = std::find(
                m_reasoningOptions.begin(),
                m_reasoningOptions.end(),
                m_store->reasoningEffort());
        m_reasoningDropdown->setSelectedIndex(
                effortIt == m_reasoningOptions.end()
                        ? 0
                        : static_cast<int>(
                                  std::distance(
                                          m_reasoningOptions.begin(),
                                          effortIt)),
                false);
        m_reasoningDropdown->setEnabled(enabled);
    }

    if (m_mobile) {
        m_profileDropdown->setDisplay(LFDisplay::None);
        m_profileDropdown->setVisible(false);
        m_profileDropdown->setEnabled(false);
        m_reasoningDropdown->setDisplay(LFDisplay::None);
        m_reasoningDropdown->setVisible(false);
        m_reasoningDropdown->setEnabled(false);
    }

    m_updatingDropdowns = false;
    if (m_addImageButton) {
        const bool canPick =
                !m_store->pickingImages() &&
                !m_store->submitting();
        m_addImageButton->setEnabled(canPick);
    }
    m_stopButton->setDisplay(
            m_store->running() ? LFDisplay::Flex : LFDisplay::None);
    m_stopButton->setVisible(m_store->running());
    m_stopButton->setEnabled(m_store->running());
    m_sendButton->setText(m_store->running() ? "插话" : "发送");
    m_input->setPlaceholder(
            m_store->submitting()
                    ? "正在提交…"
                    : m_mobile
                    ? "发消息…"
                    : "发消息…（Enter 发送，Shift+Enter 换行）");
    updateSendEnabled();

    const std::string sessionKey = m_store->currentSessionID();
    if (!m_store->loading() &&
        !m_mobile &&
        m_store->questions().empty() &&
        (!m_initialFocusApplied || sessionKey != m_focusedSessionID)) {
        m_initialFocusApplied = true;
        m_focusedSessionID = sessionKey;
        std::weak_ptr<KodaClientPage> weak = weak_from_this();
        LFEngine::getInstance().addFrameTask([weak]() {
            auto self = weak.lock();
            if (self && self->m_input && self->m_store->questions().empty()) {
                self->m_input->requestFocus();
            }
            return false;
        });
    }
}

void KodaClientPage::refreshComposerImages() {
    if (!m_attachmentHost) return;
    clearChildren(m_attachmentHost);
    const auto& images = m_store->composerImages();
    m_attachmentHost->setDisplay(
            images.empty() ? LFDisplay::None : LFDisplay::Flex);
    m_attachmentHost->setVisible(!images.empty());
    if (images.empty()) return;

    std::weak_ptr<KodaClientPage> weak = weak_from_this();
    for (const ComposerImage& image : images) {
        auto chip = LFBox::create();
        chip->setWidth(64.0f);
        chip->setHeight(64.0f);
        chip->setBackgroundColor(theme::kHover);
        chip->setBorder(
                1.0f,
                image.phase == ComposerImage::Phase::Failed
                        ? theme::kDanger
                        : theme::kBorder);
        chip->setBorderRadius(10.0f);
        chip->setMasksToBounds(false);

        if (!image.previewPath.empty()) {
            auto preview = std::make_shared<LFImage>();
            preview->setSrc(image.previewPath);
            preview->setFit(LFImageFit::Cover);
            preview->matchParentWidth();
            preview->matchParentHeight();
            preview->setBorderRadius(10.0f);
            chip->addChild(preview, LFBoxAlign::MatchParent);
        } else {
            auto placeholder = makeBlockText(
                    "图片",
                    11.5f,
                    theme::kTextFaint);
            placeholder->setTextHAlign(LFTextHAlign::Center);
            chip->addChild(placeholder, LFBoxAlign::Center);
        }

        if (image.phase == ComposerImage::Phase::Preparing) {
            auto overlay = LFBox::create();
            overlay->matchParentWidth();
            overlay->matchParentHeight();
            overlay->setBackgroundColor(0xB3FFFFFF);
            overlay->setBorderRadius(10.0f);
            auto label = makeBlockText(
                    "处理中",
                    11.0f,
                    theme::kTextDim);
            label->setTextHAlign(LFTextHAlign::Center);
            overlay->addChild(label, LFBoxAlign::Center);
            chip->addChild(overlay, LFBoxAlign::MatchParent);
        } else if (image.phase == ComposerImage::Phase::Failed) {
            auto overlay = LFBox::create();
            overlay->matchParentWidth();
            overlay->matchParentHeight();
            overlay->setBackgroundColor(0xB3FFFFFF);
            overlay->setBorderRadius(10.0f);
            auto label = makeBlockText(
                    "失败",
                    11.0f,
                    theme::kDanger,
                    LFFontWeight::SemiBold);
            label->setTextHAlign(LFTextHAlign::Center);
            overlay->addChild(label, LFBoxAlign::Center);
            chip->addChild(overlay, LFBoxAlign::MatchParent);
        }

        auto remove = makeButton(
                "×",
                18.0f,
                0xA309090B,
                0xFFFFFFFF);
        remove->setWidth(18.0f);
        remove->setPadding(LFLayoutEdge::Horizontal, 0.0f);
        remove->setBorder(0.0f, 0x00000000);
        remove->setBorderRadius(9.0f);
        remove->setFontSize(12.0f);
        remove->setClickEffect(LFClickEffect::None);
        remove->setOnClick(
                [weak, imageID = image.id](LFButton*) {
                    if (auto self = weak.lock()) {
                        self->m_store->removeComposerImage(imageID);
                    }
                });
        chip->addChild(remove, LFBoxAlign::TopRight, 3.0f, 3.0f);
        m_attachmentHost->addChild(chip);
    }
}

void KodaClientPage::updateSendEnabled() {
    if (!m_sendButton || !m_input) return;
    const bool hasText = !trimmed(m_input->getText()).empty();
    const bool hasImages = m_store->hasReadyComposerImages();
    const bool imagesReady = m_store->composerImagesReady();
    const bool canSend =
            (hasText || hasImages) &&
            imagesReady &&
            !m_store->submitting() &&
            !m_store->loading() &&
            !m_store->loadingConversation() &&
            m_store->activeWorkspace() != nullptr &&
            m_store->configurationComplete();
    m_sendButton->setEnabled(canSend);
    m_sendButton->setBackgroundColor(
            LFButtonState::Normal,
            canSend ? theme::kText : theme::kBorderStrong);
    m_sendButton->setBackgroundColor(
            LFButtonState::Disabled,
            canSend ? theme::kText : theme::kTextFaint);
}

void KodaClientPage::updateInputHeight() {
    if (!m_input) return;
    const float preferred = std::clamp(
            m_input->getPreferredHeight(),
            54.0f,
            180.0f);
    m_input->setHeight(preferred);
}

void KodaClientPage::submitCurrentInput() {
    if (!m_input ||
        m_store->submitting() ||
        m_store->loadingConversation() ||
        !m_store->activeWorkspace() ||
        !m_store->configurationComplete()) {
        return;
    }
    const std::string text = m_input->getText();
    if (trimmed(text).empty() && !m_store->hasReadyComposerImages()) return;
    m_threadPinnedToBottom = true;

    std::weak_ptr<KodaClientPage> weak = weak_from_this();
    m_store->submitPrompt(
            text,
            [weak](bool accepted) {
                auto self = weak.lock();
                if (!self || !accepted || !self->m_input) return;
                self->m_input->setText("");
                self->m_input->requestFocus();
                self->updateSendEnabled();
            });
}

void KodaClientPage::refreshStatus() {
    clearChildren(m_statusHost);

    auto line = LFBox::create();
    line->matchParentWidth();
    line->setHeight(1.0f);
    line->setBackgroundColor(theme::kBorder);
    m_statusHost->addChild(line);

    auto status = LFLinear::createHorizontal();
    status->matchParentWidth();
    status->wrapContentHeight();
    status->setPadding(
            LFLayoutEdge::Horizontal,
            m_mobile ? 16.0f : 24.0f);
    status->setPadding(LFLayoutEdge::Vertical, 9.0f);
    status->setGravity(LFAlignment::Start, LFAlignment::Center);
    status->setSpacing(10.0f);
    m_statusHost->addChild(status);

    const bool error = !m_store->error().empty();
    auto detail = LFLinear::createVertical();
    detail->setFlexGrow(1.0f);
    detail->setFlexShrink(1.0f);
    detail->wrapContentHeight();
    detail->setSpacing(2.0f);
    status->addChild(detail);

    const auto usage = m_store->contextUsage();
    const long long window = m_store->contextWindow();
    std::string contextLine = "上下文 ";
    if (usage) {
        contextLine += formatTokens(usage->total());
        if (window > 0) {
            contextLine += " / " + formatTokens(window);
            const long long percent = std::clamp<long long>(
                    static_cast<long long>(
                            std::round(
                                    100.0 *
                                    static_cast<double>(usage->total()) /
                                    static_cast<double>(window))),
                    0,
                    100);
            contextLine += "（" +
                    std::to_string(percent) +
                    "%）";
        }
    } else {
        contextLine += window > 0 ? "— / " + formatTokens(window) : "—";
    }
    const long long outputReserve = m_store->maxOutputTokens();
    if (outputReserve > 0) {
        contextLine += " · 单轮输出预留 " + formatTokens(outputReserve);
    }
    auto primary = makeBlockText(
            contextLine,
            11.5f,
            theme::kTextDim,
            LFFontWeight::Medium);
    primary->setMaxLines(1);
    detail->addChild(primary);

    const std::string secondaryText = error
            ? "错误：" + m_store->error()
            : (!m_store->compactionNote().empty()
                       ? m_store->compactionNote()
                       : "暂无上下文压缩记录");
    auto secondary = makeBlockText(
            secondaryText,
            10.5f,
            error ? theme::kDanger : theme::kTextFaint);
    secondary->setMaxLines(2);
    detail->addChild(secondary);

    std::string connection;
    uint32_t connectionColor = theme::kTextFaint;
    if (m_store->loading()) {
        connection = "连接中";
        connectionColor = theme::kWarning;
    } else if (error) {
        connection = "请求失败";
        connectionColor = theme::kDanger;
    } else if (m_store->connected()) {
        connection = "已连接";
        connectionColor = theme::kSuccess;
    } else if (m_store->serverConnected()) {
        connection = "服务已连接";
        connectionColor = theme::kSuccess;
    } else {
        connection = "未连接";
        connectionColor = theme::kDanger;
    }
    auto connectionText = makeText(
            connection,
            11.5f,
            connectionColor,
            LFFontWeight::Medium);

    auto connectionIndicator = LFLinear::createHorizontal();
    connectionIndicator->wrapContentHeight();
    connectionIndicator->setGravity(LFAlignment::Start, LFAlignment::Center);
    connectionIndicator->setSpacing(6.0f);
    status->addChild(connectionIndicator);

    auto connectionDot = LFBox::create();
    connectionDot->setWidth(kStatusDotSize);
    connectionDot->setHeight(kStatusDotSize);
    connectionDot->setBorderRadius(kStatusDotSize * 0.5f);
    connectionDot->setBackgroundColor(connectionColor);
    connectionIndicator->addChild(connectionDot);
    connectionIndicator->addChild(connectionText);
}

void KodaClientPage::showSessionActions() {
    const Session* session = m_store->currentSession();
    if (!session) return;

    if (!m_sessionOverlay) {
        m_sessionOverlay = LFOverlay::create();
        m_sessionOverlay->setModal(true);
        m_sessionOverlay->setDismissOnBarrierTap(true);
        m_sessionOverlay->setBarrierColor(0x7309090B);
        m_sessionOverlay->setOnDismiss([weak = weak_from_this()]() {
            auto self = weak.lock();
            if (self && !self->m_mobile && self->m_input &&
                self->m_store->questions().empty()) {
                self->m_input->requestFocus();
            }
        });
    }

    auto panel = LFLinear::createVertical();
    panel->setFocusable(true);
    panel->setWidth(m_mobile ? 340.0f : 360.0f);
    panel->wrapContentHeight();
    panel->setPadding(LFLayoutEdge::All, 20.0f);
    panel->setSpacing(10.0f);
    panel->setBackgroundColor(theme::kBackground);
    panel->setBorder(1.0f, theme::kBorderStrong);
    panel->setBorderRadius(14.0f);
    panel->setShadow(0.0f, 8.0f, 30.0f, 0.0f, 0x1F000000);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->wrapContentHeight();
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    panel->addChild(header);

    auto heading = makeText(
            "会话操作",
            17.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    heading->setFlexGrow(1.0f);
    header->addChild(heading);

    std::weak_ptr<LFOverlay> weakOverlay = m_sessionOverlay;
    auto close = makeButton(
            "关闭",
            32.0f,
            0x00000000,
            theme::kTextDim);
    close->setBorder(0.0f, 0x00000000);
    close->setOnClick([weakOverlay](LFButton*) {
        if (auto overlay = weakOverlay.lock()) overlay->dismiss();
    });
    header->addChild(close);

    panel->addChild(makeBlockText(
            session->title,
            12.5f,
            theme::kTextDim));

    auto hint = makeBlockText(
            session->pinnedAt ? "当前已置顶" : "当前未置顶",
            11.5f,
            theme::kTextFaint);
    panel->addChild(hint);

    auto rename = makeButton("重命名会话", 38.0f);
    rename->matchParentWidth();
    rename->setOnClick(
            [weak = weak_from_this(), weakOverlay](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                if (auto overlay = weakOverlay.lock()) overlay->dismiss();
                self->showSessionRename();
            });
    panel->addChild(rename);

    const bool pinned = session->pinnedAt.has_value();
    auto pin = makeButton(
            pinned ? "取消置顶" : "置顶会话",
            38.0f);
    pin->matchParentWidth();
    std::weak_ptr<LFButton> weakPin = pin;
    pin->setOnClick(
            [weak = weak_from_this(),
             weakOverlay,
             id = session->id,
             weakPin,
             hint,
             next = !pinned](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                auto pin = weakPin.lock();
                if (!pin) return;
                pin->setEnabled(false);
                hint->setText("正在更新置顶状态…");
                hint->setTextColor(theme::kTextFaint);
                self->m_store->pinSession(
                        id,
                        next,
                        [weak,
                         weakOverlay,
                         id,
                         weakPin,
                         hint,
                         next](bool ok) {
                            auto self = weak.lock();
                            if (!self) return;
                            auto pin = weakPin.lock();
                            if (!pin) return;
                            pin->setEnabled(true);
                            if (!ok) {
                                hint->setText(
                                        self->m_store->error().empty()
                                                ? "置顶状态更新失败"
                                                : self->m_store->error());
                                hint->setTextColor(theme::kDanger);
                                return;
                            }
                            pin->setText(next ? "取消置顶" : "置顶会话");
                            hint->setText(
                                    next ? "当前已置顶" : "当前未置顶");
                            hint->setTextColor(theme::kSuccess);
                            if (auto overlay = weakOverlay.lock()) {
                                overlay->dismiss();
                            }
                        });
            });
    panel->addChild(pin);

    auto deleteHint = makeBlockText(
            "删除会永久移除会话及聊天记录。",
            11.5f,
            theme::kTextFaint);
    panel->addChild(deleteHint);

    auto remove = makeButton(
            "删除会话",
            38.0f,
            theme::kBackground,
            theme::kDanger);
    remove->matchParentWidth();
    remove->setBorder(1.0f, 0xFFF0CFCF);
    auto deleteArmed = std::make_shared<bool>(false);
    std::weak_ptr<LFButton> weakRemove = remove;
    remove->setOnClick(
            [weak = weak_from_this(),
             weakOverlay,
             id = session->id,
             weakRemove,
             deleteHint,
             deleteArmed](LFButton*) {
                auto remove = weakRemove.lock();
                if (!remove) return;
                if (!*deleteArmed) {
                    *deleteArmed = true;
                    remove->setText("确认永久删除");
                    remove->setBackgroundColor(
                            LFButtonState::Normal,
                            theme::kDanger);
                    remove->setTextColor(0xFFFFFFFF);
                    remove->setBorder(0.0f, 0x00000000);
                    deleteHint->setText(
                            "再次点击将永久删除会话及聊天记录。");
                    deleteHint->setTextColor(theme::kDanger);
                    return;
                }
                auto self = weak.lock();
                if (!self) return;
                remove->setEnabled(false);
                deleteHint->setText("正在删除会话…");
                self->m_store->deleteSession(
                        id,
                        [weakOverlay,
                         weakRemove,
                         deleteHint,
                         deleteArmed](bool ok) {
                            auto remove = weakRemove.lock();
                            if (!remove) return;
                            if (!ok) {
                                *deleteArmed = false;
                                remove->setEnabled(true);
                                remove->setText("删除会话");
                                deleteHint->setText("会话删除失败");
                                deleteHint->setTextColor(theme::kDanger);
                                return;
                            }
                            if (auto overlay = weakOverlay.lock()) {
                                overlay->dismiss();
                            }
                        });
            });
    panel->addChild(remove);

    m_sessionOverlay->show(panel, LFBoxAlign::Center);
    panel->setOnKeyDown(
            [weakOverlay](LFKeyEvent& event) {
                if (event.keyCode != LFKeyCode::Escape) return;
                if (auto overlay = weakOverlay.lock()) {
                    overlay->dismiss();
                }
                event.stopPropagation();
            });
    LFEngine::getInstance().addFrameTask([weakPanel = std::weak_ptr<LFLinear>(panel)]() {
        if (auto target = weakPanel.lock()) {
            target->requestFocus();
        }
        return false;
    });
}

void KodaClientPage::showMobileNavigation() {
    if (!m_mobile) return;

    if (!m_mobileNavigationOverlay) {
        m_mobileNavigationOverlay = LFOverlay::create();
        m_mobileNavigationOverlay->setModal(true);
        m_mobileNavigationOverlay->setDismissOnBarrierTap(true);
        m_mobileNavigationOverlay->setBarrierColor(0x4D000000);
    }

    const float windowWidth =
            LFEngine::getInstance().getWindowWidth();
    const float windowHeight =
            LFEngine::getInstance().getWindowHeight();
    auto panel = LFLinear::createVertical();
    panel->setWidth(std::min(320.0f, std::max(280.0f, windowWidth * 0.82f)));
    panel->setHeight(windowHeight);
    panel->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    panel->setPadding(LFLayoutEdge::Top, 16.0f);
    panel->setPadding(LFLayoutEdge::Bottom, 16.0f);
    panel->setSpacing(12.0f);
    panel->setBackgroundColor(theme::kPanel);
    panel->setShadow(6.0f, 0.0f, 28.0f, 0.0f, 0x26000000);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->setHeight(40.0f);
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    panel->addChild(header);

    auto logo = LFBox::create();
    logo->setWidth(30.0f);
    logo->setHeight(30.0f);
    logo->setBackgroundColor(theme::kHover);
    logo->setBorderRadius(8.0f);
    logo->addChild(makeIcon("icon_leaf.png", 18.0f), LFBoxAlign::Center);
    header->addChild(logo);

    auto heading = makeText(
            "Koda",
            18.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    heading->setFlexGrow(1.0f);
    header->addChild(heading);

    std::weak_ptr<LFOverlay> weakOverlay = m_mobileNavigationOverlay;
    auto close = makeIconButton(
            "icon_close.png",
            36.0f,
            18.0f,
            theme::kPanel,
            theme::kHover,
            theme::kBorder,
            9.0f);
    close->setOnClick([weakOverlay](LFButton*) {
        if (auto overlay = weakOverlay.lock()) overlay->dismiss();
    });
    header->addChild(close);

    auto newSession = LFButton::create();
    newSession->matchParentWidth();
    newSession->setHeight(42.0f);
    newSession->setBackgroundColor(LFButtonState::Normal, theme::kAccentSoft);
    newSession->setBackgroundColor(LFButtonState::Pressed, theme::kBorderStrong);
    newSession->setBackgroundColor(LFButtonState::Disabled, theme::kHover);
    newSession->setBorder(0.0f, theme::kBorder);
    newSession->setBorderRadius(10.0f);
    newSession->setClickEffect(LFClickEffect::None);
    newSession->setEnabled(m_store->activeWorkspace() != nullptr);
    newSession->setOnClick([store = m_store, weakOverlay](LFButton*) {
        store->startNewSession();
        if (auto overlay = weakOverlay.lock()) overlay->dismiss();
    });
    auto newSessionContent = LFLinear::createHorizontal();
    newSessionContent->matchParentWidth();
    newSessionContent->matchParentHeight();
    newSessionContent->setGravity(LFAlignment::Center, LFAlignment::Center);
    newSessionContent->setSpacing(7.0f);
    newSessionContent->addChild(makeIcon("icon_add.png", 17.0f));
    newSessionContent->addChild(makeText(
            "新会话",
            13.5f,
            theme::kText,
            LFFontWeight::Medium));
    newSession->addChild(newSessionContent, LFBoxAlign::MatchParent);
    panel->addChild(newSession);

    const Workspace* workspace = m_store->activeWorkspace();
    if (!workspace) {
        panel->addChild(makeBlockText(
                "当前工作区不可用。",
                13.0f,
                theme::kTextFaint));
    } else {
        auto workspaceCard = LFLinear::createVertical();
        workspaceCard->matchParentWidth();
        workspaceCard->wrapContentHeight();
        workspaceCard->setPadding(LFLayoutEdge::All, 12.0f);
        workspaceCard->setSpacing(6.0f);
        workspaceCard->setBackgroundColor(theme::kHover);
        workspaceCard->setBorderRadius(10.0f);
        auto workspaceTitle = LFLinear::createHorizontal();
        workspaceTitle->matchParentWidth();
        workspaceTitle->wrapContentHeight();
        workspaceTitle->setGravity(LFAlignment::Start, LFAlignment::Center);
        workspaceTitle->setSpacing(7.0f);
        workspaceTitle->addChild(makeIcon("icon_folder.png", 16.0f));
        workspaceTitle->addChild(makeText(
                "当前工作区",
                12.0f,
                theme::kText,
                LFFontWeight::Medium));
        workspaceCard->addChild(workspaceTitle);
        auto workspacePath = makeBlockText(
                workspace->directory,
                11.5f,
                theme::kTextDim);
        workspacePath->setMaxLines(3);
        workspaceCard->addChild(workspacePath);
        panel->addChild(workspaceCard);

        size_t sessionCount = 0;
        for (const Session& session : m_store->sessions()) {
            if (session.directory == workspace->directory) ++sessionCount;
        }
        auto recentHeader = LFLinear::createHorizontal();
        recentHeader->matchParentWidth();
        recentHeader->wrapContentHeight();
        recentHeader->setGravity(LFAlignment::Start, LFAlignment::Center);
        recentHeader->setSpacing(8.0f);
        auto recentTitle = makeText(
                "最近会话",
                12.0f,
                theme::kTextDim,
                LFFontWeight::Medium);
        recentTitle->setFlexGrow(1.0f);
        recentHeader->addChild(recentTitle);
        recentHeader->addChild(makeText(
                std::to_string(sessionCount),
                11.5f,
                theme::kTextFaint));
        panel->addChild(recentHeader);

        auto scroll = LFScrollView::createVertical();
        scroll->matchParentWidth();
        scroll->setFlexGrow(1.0f);
        scroll->setFlexShrink(1.0f);
        scroll->setFlexBasis(0.0f);
        scroll->setMinHeight(0.0f);
        scroll->setBounces(true);
        panel->addChild(scroll);

        auto content = LFLinear::createVertical();
        content->matchParentWidth();
        content->wrapContentHeight();
        content->setSpacing(8.0f);
        scroll->addChild(content);
        for (const Session& session : m_store->sessions()) {
            if (session.directory != workspace->directory) continue;
            content->addChild(createSessionRow(session));
        }
        if (sessionCount == 0) {
            auto empty = makeBlockText(
                    "还没有会话。",
                    13.0f,
                    theme::kTextFaint);
            empty->setTextHAlign(LFTextHAlign::Center);
            empty->setMargin(LFLayoutEdge::Top, 28.0f);
            content->addChild(empty);
        }
    }

    auto makeNavigationRow = [weak = weak_from_this(), weakOverlay](
                                      const std::string& icon,
                                      const std::string& label,
                                      const std::string& detail,
                                      bool settingsRow) {
        auto button = LFButton::create();
        button->matchParentWidth();
        button->setHeight(44.0f);
        button->setBackgroundColor(LFButtonState::Normal, theme::kPanel);
        button->setBackgroundColor(LFButtonState::Pressed, theme::kHover);
        button->setBorder(0.0f, theme::kBorder);
        button->setBorderRadius(9.0f);
        button->setClickEffect(LFClickEffect::None);
        auto row = LFLinear::createHorizontal();
        row->matchParentWidth();
        row->matchParentHeight();
        row->setPadding(LFLayoutEdge::Horizontal, 8.0f);
        row->setGravity(LFAlignment::Start, LFAlignment::Center);
        row->setSpacing(9.0f);
        row->addChild(makeIcon(icon, 18.0f));
        auto text = makeText(
                label,
                13.5f,
                theme::kText,
                LFFontWeight::Medium);
        text->setFlexGrow(1.0f);
        row->addChild(text);
        if (!detail.empty()) {
            row->addChild(makeText(
                    detail,
                    11.5f,
                    theme::kTextDim));
        }
        row->addChild(makeIcon("icon_chevron_right.png", 16.0f));
        button->addChild(row, LFBoxAlign::MatchParent);
        button->setOnClick(
                [weak, weakOverlay, settingsRow](LFButton*) {
                    auto self = weak.lock();
                    if (!self) return;
                    if (auto overlay = weakOverlay.lock()) overlay->dismiss();
                    if (settingsRow) {
                        self->showSettings();
                    } else {
                        self->showPromptProfiles();
                    }
                });
        return button;
    };

    auto divider = LFBox::create();
    divider->matchParentWidth();
    divider->setHeight(1.0f);
    divider->setBackgroundColor(theme::kBorder);
    panel->addChild(divider);

    std::string profileLabel;
    for (const PromptProfileSummary& profile : m_store->promptProfiles()) {
        if (profile.id == m_store->promptProfileID()) {
            profileLabel = profile.name;
            break;
        }
    }
    panel->addChild(makeNavigationRow(
            "icon_smart_toy.png",
            "智能体",
            profileLabel,
            false));
    panel->addChild(makeNavigationRow(
            "icon_settings.png",
            "设置",
            {},
            true));

    m_mobileNavigationOverlay->show(panel, LFBoxAlign::CenterLeft);
}

void KodaClientPage::showSessionRename() {
    const Session* session = m_store->currentSession();
    if (!session) return;

    if (!m_sessionOverlay) {
        m_sessionOverlay = LFOverlay::create();
        m_sessionOverlay->setModal(true);
        m_sessionOverlay->setDismissOnBarrierTap(true);
        m_sessionOverlay->setBarrierColor(0x7309090B);
        m_sessionOverlay->setOnDismiss([weak = weak_from_this()]() {
            auto self = weak.lock();
            if (self && !self->m_mobile && self->m_input &&
                self->m_store->questions().empty()) {
                self->m_input->requestFocus();
            }
        });
    }

    auto panel = LFLinear::createVertical();
    panel->setWidth(m_mobile ? 360.0f : 420.0f);
    panel->wrapContentHeight();
    panel->setPadding(LFLayoutEdge::All, 20.0f);
    panel->setSpacing(10.0f);
    panel->setBackgroundColor(theme::kBackground);
    panel->setBorder(1.0f, theme::kBorderStrong);
    panel->setBorderRadius(14.0f);
    panel->setShadow(0.0f, 8.0f, 30.0f, 0.0f, 0x1F000000);

    panel->addChild(makeBlockText(
            "重命名会话",
            17.0f,
            theme::kText,
            LFFontWeight::SemiBold));
    panel->addChild(makeBlockText(
            "标题不能为空，首尾空白会被去除。",
            11.5f,
            theme::kTextFaint));

    auto input = LFInput::create();
    input->matchParentWidth();
    input->setHeight(40.0f);
    input->setFontSize(13.5f);
    input->setText(session->title);
    input->setPlaceholder("输入会话标题");
    panel->addChild(input);

    auto hint = makeBlockText(
            "",
            11.5f,
            theme::kDanger);
    hint->setVisible(false);
    hint->setDisplay(LFDisplay::None);
    panel->addChild(hint);

    auto actions = LFLinear::createHorizontal();
    actions->matchParentWidth();
    actions->wrapContentHeight();
    actions->setGravity(LFAlignment::End, LFAlignment::Center);
    actions->setSpacing(8.0f);
    panel->addChild(actions);

    std::weak_ptr<LFOverlay> weakOverlay = m_sessionOverlay;
    auto cancel = makeButton("取消", 36.0f);
    cancel->setWidth(76.0f);
    cancel->setOnClick([weakOverlay](LFButton*) {
        if (auto overlay = weakOverlay.lock()) overlay->dismiss();
    });
    actions->addChild(cancel);

    auto save = makeButton(
            "保存标题",
            36.0f,
            theme::kText,
            0xFFFFFFFF);
    save->setBorder(0.0f, 0x00000000);
    std::weak_ptr<LFButton> weakSave = save;
    save->setOnClick(
            [weak = weak_from_this(),
             weakOverlay,
             id = session->id,
             input,
             hint,
             weakSave](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                auto save = weakSave.lock();
                if (!save) return;
                const std::string title = trimmed(input->getText());
                if (title.empty()) {
                    hint->setText("标题不能为空");
                    hint->setVisible(true);
                    hint->setDisplay(LFDisplay::Flex);
                    return;
                }
                save->setEnabled(false);
                hint->setText("正在保存标题…");
                hint->setTextColor(theme::kTextFaint);
                hint->setVisible(true);
                hint->setDisplay(LFDisplay::Flex);
                self->m_store->renameSession(
                        id,
                        title,
                        [weak,
                         weakOverlay,
                         hint,
                         weakSave](bool ok) {
                            auto self = weak.lock();
                            if (!self) return;
                            auto save = weakSave.lock();
                            if (!save) return;
                            save->setEnabled(true);
                            if (!ok) {
                                hint->setText(
                                        self->m_store->error().empty()
                                                ? "标题保存失败"
                                                : self->m_store->error());
                                hint->setTextColor(theme::kDanger);
                                return;
                            }
                            if (auto overlay = weakOverlay.lock()) {
                                overlay->dismiss();
                            }
                        });
            });
    actions->addChild(save);

    m_sessionOverlay->show(panel, LFBoxAlign::Center);
    std::weak_ptr<LFInput> weakInput = input;
    std::weak_ptr<LFOverlay> weakRenameOverlay = m_sessionOverlay;
    input->setOnShortcut(
            [weakRenameOverlay](
                    LFKeyCode key,
                    uint32_t) {
                if (key != LFKeyCode::Escape) return false;
                if (auto overlay = weakRenameOverlay.lock()) {
                    overlay->dismiss();
                }
                return true;
            });
    LFEngine::getInstance().addFrameTask([weakInput]() {
        if (auto target = weakInput.lock()) target->requestFocus();
        return false;
    });
}

void KodaClientPage::showSettings() {
    LFEventDispatcher::getInstance().clearFocus();
    if (!m_settingsPanel) {
        m_settingsPanel = AgentSettingsPanel::create(
                m_store,
                m_mobile,
                [weak = weak_from_this()]() {
                    auto self = weak.lock();
                    if (self && !self->m_mobile && self->m_input &&
                        self->m_store->questions().empty()) {
                        self->m_input->requestFocus();
                    }
                });
    }
    m_settingsPanel->show();
}

void KodaClientPage::showPromptProfiles() {
    LFEventDispatcher::getInstance().clearFocus();
    if (!m_promptProfilesPanel) {
        m_promptProfilesPanel = AgentPromptProfilesPanel::create(
                m_store,
                m_mobile,
                [weak = weak_from_this()]() {
                    auto self = weak.lock();
                    if (self && !self->m_mobile && self->m_input &&
                        self->m_store->questions().empty()) {
                        self->m_input->requestFocus();
                    }
                });
    }
    m_promptProfilesPanel->show();
}

} // namespace koda_client
