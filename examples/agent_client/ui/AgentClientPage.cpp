#include "AgentClientPage.h"

#include "AgentTheme.h"
#include "LFMarkdownParser.h"
#include "LFMarkdownRenderer.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

namespace agent_client {

namespace {

constexpr uint32_t kLinkBlue = 0xFF2563EB;
constexpr uint32_t kUserBubble = 0xFFFAFAFA;

void clearChildren(const LFNode::Ptr& node) {
    if (!node) return;
    const auto children = node->getChildren();
    for (const LFNode::Ptr& child : children) {
        node->removeChild(child);
    }
}

std::shared_ptr<LFText> makeText(
        const std::string& value,
        float size = 14.0f,
        uint32_t color = theme::kText,
        LFFontWeight weight = LFFontWeight::Regular) {
    auto text = std::make_shared<LFText>();
    text->setText(value);
    text->setFontSize(size);
    text->setFontWeight(weight);
    text->setTextColor(color);
    text->setLineHeight(1.45f);
    text->wrapContentWidth();
    text->wrapContentHeight();
    return text;
}

std::shared_ptr<LFText> makeBlockText(
        const std::string& value,
        float size = 14.0f,
        uint32_t color = theme::kText,
        LFFontWeight weight = LFFontWeight::Regular) {
    auto text = makeText(value, size, color, weight);
    text->matchParentWidth();
    text->wrapContentHeight();
    return text;
}

std::shared_ptr<LFButton> makeButton(
        const std::string& label,
        float height = 32.0f,
        uint32_t background = theme::kPanel,
        uint32_t textColor = theme::kText) {
    auto button = LFButton::create(label);
    button->setHeight(height);
    button->setBackgroundColor(LFButtonState::Normal, background);
    button->setBackgroundColor(LFButtonState::Pressed, theme::kHover);
    button->setBackgroundColor(LFButtonState::Disabled, theme::kHover);
    button->setTextColor(textColor);
    button->setFontSize(13.0f);
    button->setFontWeight(LFFontWeight::Medium);
    button->setBorder(1.0f, theme::kBorder);
    button->setBorderRadius(8.0f);
    button->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    return button;
}

std::string trimmed(const std::string& value) {
    const size_t begin = value.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const size_t end = value.find_last_not_of(" \t\r\n");
    return value.substr(begin, end - begin + 1);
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
    theme.backgroundColor = agent_client::theme::kBackground;
    theme.textColor = agent_client::theme::kText;
    theme.boldTextColor = agent_client::theme::kText;
    theme.italicTextColor = agent_client::theme::kTextDim;
    theme.headingColor = agent_client::theme::kText;
    theme.linkColor = kLinkBlue;
    theme.codeTextColor = agent_client::theme::kText;
    theme.inlineCodeTextColor = 0xFFBE123C;
    theme.inlineCodeBackgroundColor = agent_client::theme::kCodeBackground;
    theme.codeBlockBackgroundColor = agent_client::theme::kCodeBackground;
    theme.quoteBackgroundColor = agent_client::theme::kPanel;
    theme.quoteBarColor = agent_client::theme::kBorderStrong;
    theme.tableBorderColor = agent_client::theme::kBorder;
    theme.tableHeaderBackgroundColor = agent_client::theme::kPanel;
    theme.tableBodyBackgroundColor = agent_client::theme::kBackground;
    theme.dividerColor = agent_client::theme::kBorder;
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

std::string effortLabel(const std::string& effort) {
    if (effort == "none") return "不思考";
    if (effort == "minimal") return "极低";
    if (effort == "low") return "低";
    if (effort == "medium") return "中";
    if (effort == "high") return "高";
    if (effort == "xhigh") return "极高";
    if (effort == "max") return "最大";
    return effort;
}

} // namespace

std::shared_ptr<AgentClientPage> AgentClientPage::create(
        std::shared_ptr<AgentClientStore> store) {
    return std::shared_ptr<AgentClientPage>(
            new AgentClientPage(std::move(store)));
}

AgentClientPage::AgentClientPage(std::shared_ptr<AgentClientStore> store)
    : m_store(std::move(store)) {
}

void AgentClientPage::mount(const LFPage::Ptr& page) {
    m_page = page;
    build();

    std::weak_ptr<AgentClientPage> weak = weak_from_this();
    m_store->setChangeHandler([weak](ChangeFlags changes) {
        if (auto self = weak.lock()) {
            self->handleStoreChanged(changes);
        }
    });
    refreshAll();
}

void AgentClientPage::build() {
    m_rootRow = LFLinear::createHorizontal();
    m_rootRow->matchParentWidth();
    m_rootRow->matchParentHeight();
    m_rootRow->setBackgroundColor(theme::kBackground);

    m_sidebarHost = LFLinear::createVertical();
    m_sidebarHost->setWidth(theme::kSidebarWidth);
    m_sidebarHost->matchParentHeight();
    m_sidebarHost->setBackgroundColor(theme::kPanel);
    m_rootRow->addChild(m_sidebarHost);

    m_mainColumn = LFLinear::createVertical();
    m_mainColumn->setFlexGrow(1.0f);
    m_mainColumn->setFlexShrink(1.0f);
    m_mainColumn->matchParentHeight();
    m_mainColumn->setBackgroundColor(theme::kBackground);
    m_rootRow->addChild(m_mainColumn);

    m_headerHost = LFLinear::createVertical();
    m_headerHost->setHeight(theme::kHeaderHeight);
    m_headerHost->matchParentWidth();
    m_headerHost->setBackgroundColor(theme::kBackground);
    m_mainColumn->addChild(m_headerHost);

    m_threadScroll = LFScrollView::createVertical();
    m_threadScroll->setFlexGrow(1.0f);
    m_threadScroll->setFlexShrink(1.0f);
    m_threadScroll->matchParentWidth();
    m_threadScroll->setBackgroundColor(theme::kBackground);
    m_threadScroll->setBounces(true);
    m_mainColumn->addChild(m_threadScroll);

    m_threadContent = LFLinear::createVertical();
    m_threadContent->matchParentWidth();
    m_threadContent->wrapContentHeight();
    m_threadContent->setPadding(LFLayoutEdge::Horizontal, theme::kContentPadding);
    m_threadContent->setPadding(LFLayoutEdge::Top, 20.0f);
    m_threadContent->setPadding(LFLayoutEdge::Bottom, 12.0f);
    m_threadScroll->addChild(m_threadContent);

    m_interactionHost = LFLinear::createVertical();
    m_interactionHost->matchParentWidth();
    m_interactionHost->wrapContentHeight();
    m_interactionHost->setPadding(
            LFLayoutEdge::Horizontal,
            theme::kContentPadding);
    m_mainColumn->addChild(m_interactionHost);

    m_composerHost = LFLinear::createVertical();
    m_composerHost->matchParentWidth();
    m_composerHost->wrapContentHeight();
    m_composerHost->setPadding(
            LFLayoutEdge::Horizontal,
            theme::kContentPadding);
    m_composerHost->setPadding(LFLayoutEdge::Bottom, 8.0f);
    m_mainColumn->addChild(m_composerHost);

    auto composer = LFLinear::createVertical();
    composer->matchParentWidth();
    composer->wrapContentHeight();
    composer->setSpacing(8.0f);
    composer->setPadding(LFLayoutEdge::Horizontal, 14.0f);
    composer->setPadding(LFLayoutEdge::Top, 12.0f);
    composer->setPadding(LFLayoutEdge::Bottom, 10.0f);
    composer->setBackgroundColor(theme::kBackground);
    composer->setBorder(1.0f, theme::kBorder);
    composer->setBorderRadius(18.0f);
    composer->setShadow(
            0.0f,
            5.0f,
            20.0f,
            0.0f,
            0x0D09090B);
    m_composerHost->addChild(composer);

    m_input = LFTextArea::create();
    m_input->matchParentWidth();
    m_input->setHeight(66.0f);
    m_input->setFontSize(14.0f);
    m_input->setLineHeight(1.55f);
    m_input->setTextColor(theme::kText);
    m_input->setPlaceholderColor(theme::kTextFaint);
    m_input->setCursorColor(theme::kText);
    m_input->setPlaceholder("发消息…（Enter 发送，Shift+Enter 换行）");
    std::weak_ptr<AgentClientPage> weak = weak_from_this();
    m_input->setOnChange([weak](const std::string&) {
        if (auto self = weak.lock()) self->updateSendEnabled();
    });
    m_input->setOnSubmit([weak](const std::string&) {
        if (auto self = weak.lock()) self->submitCurrentInput();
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

    auto toolbarSpacer = LFBox::create();
    toolbarSpacer->setMinWidth(1.0f);
    toolbarSpacer->setFlexGrow(1.0f);
    toolbar->addChild(toolbarSpacer);

    auto configureDropdown = [](const std::shared_ptr<LFDropdown>& dropdown,
                                float width) {
        dropdown->setWidth(width);
        dropdown->setDisplayMode(LFDropdownDisplayMode::Popup);
        dropdown->setOptionHeight(34.0f);
        dropdown->setMaxPanelHeight(240.0f);
        dropdown->setFontSize(11.5f);
        dropdown->setCornerRadius(8.0f);
        dropdown->setBorderColor(theme::kBorder);
        dropdown->setTriggerBackgroundColor(theme::kPanel, theme::kHover);
        dropdown->setPanelBackgroundColor(theme::kBackground);
        dropdown->setOptionBackgroundColor(
                theme::kBackground,
                theme::kHover,
                theme::kHover);
        dropdown->setTextColor(theme::kTextDim);
        dropdown->setSelectedTextColor(theme::kText);
        dropdown->setPlaceholderColor(theme::kTextFaint);
        if (dropdown->getTriggerButton()) {
            dropdown->getTriggerButton()->setHeight(32.0f);
        }
    };

    m_modelDropdown = LFDropdown::create();
    configureDropdown(m_modelDropdown, 132.0f);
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
    toolbar->addChild(m_modelDropdown);

    m_profileDropdown = LFDropdown::create();
    configureDropdown(m_profileDropdown, 90.0f);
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
    configureDropdown(m_reasoningDropdown, 90.0f);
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
            "II",
            34.0f,
            theme::kDanger,
            0xFFFFFFFF);
    m_stopButton->setWidth(34.0f);
    m_stopButton->setClickEffect(LFClickEffect::None);
    m_stopButton->setBorder(0.0f, 0x00000000);
    m_stopButton->setBorderRadius(17.0f);
    m_stopButton->setFontSize(12.0f);
    m_stopButton->setOnClick([store = m_store](LFButton*) {
        store->interrupt();
    });
    toolbar->addChild(m_stopButton);

    m_sendButton = makeButton(
            ">",
            34.0f,
            theme::kText,
            0xFFFFFFFF);
    m_sendButton->setWidth(34.0f);
    m_sendButton->setClickEffect(LFClickEffect::None);
    m_sendButton->setBorder(0.0f, 0x00000000);
    m_sendButton->setBorderRadius(17.0f);
    m_sendButton->setFontSize(17.0f);
    m_sendButton->setFontWeight(LFFontWeight::SemiBold);
    m_sendButton->setOnClick([weak](LFButton*) {
        if (auto self = weak.lock()) self->submitCurrentInput();
    });
    toolbar->addChild(m_sendButton);

    m_statusHost = LFLinear::createVertical();
    m_statusHost->matchParentWidth();
    m_statusHost->wrapContentHeight();
    m_mainColumn->addChild(m_statusHost);

    m_page->addChild(m_rootRow);
}

void AgentClientPage::handleStoreChanged(ChangeFlags changes) {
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

void AgentClientPage::scheduleSidebarRefresh() {
    if (m_sidebarRefreshQueued) return;
    m_sidebarRefreshQueued = true;
    std::weak_ptr<AgentClientPage> weak = weak_from_this();
    LFEngine::getInstance().addFrameTask([weak]() {
        auto self = weak.lock();
        if (!self) return false;
        self->m_sidebarRefreshQueued = false;
        self->refreshSidebar();
        return false;
    });
}

void AgentClientPage::scheduleThreadRefresh() {
    if (m_threadRefreshQueued) return;
    m_threadRefreshQueued = true;
    std::weak_ptr<AgentClientPage> weak = weak_from_this();
    LFEngine::getInstance().addFrameTask([weak]() {
        auto self = weak.lock();
        if (!self) return false;
        self->m_threadRefreshQueued = false;
        self->refreshThread();
        return false;
    });
}

void AgentClientPage::scheduleThreadScrollToBottom() {
    std::weak_ptr<AgentClientPage> weak = weak_from_this();
    LFEngine::getInstance().addFrameTask([weak]() {
        auto self = weak.lock();
        if (self && self->m_threadScroll) {
            self->m_threadScroll->scrollTo(-1.0e9f, false);
        }
        return false;
    });
}

void AgentClientPage::refreshAll() {
    refreshSidebar();
    refreshHeader();
    refreshThread();
    refreshInteractions();
    refreshComposer();
    refreshStatus();
}

void AgentClientPage::refreshSidebar() {
    clearChildren(m_sidebarHost);

    auto brand = LFLinear::createHorizontal();
    brand->matchParentWidth();
    brand->setHeight(52.0f);
    brand->setPadding(LFLayoutEdge::Horizontal, 20.0f);
    brand->setGravity(LFAlignment::Start, LFAlignment::Center);
    brand->setSpacing(8.0f);
    m_sidebarHost->addChild(brand);

    auto brandName = makeText(
            "EasyCode",
            18.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    brandName->setFlexGrow(1.0f);
    brand->addChild(brandName);

    auto settingsButton = makeButton(
            "设置",
            28.0f,
            0x00000000,
            theme::kTextDim);
    settingsButton->setBorder(0.0f, 0x00000000);
    settingsButton->setFontSize(12.0f);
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

    auto newSession = makeButton(
            "＋  新会话",
            42.0f,
            theme::kAccentSoft,
            theme::kText);
    newSession->matchParentWidth();
    newSession->setFontSize(13.0f);
    newSession->setFontWeight(LFFontWeight::SemiBold);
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

    auto addWorkspace = makeButton(
            "＋",
            28.0f,
            0x00000000,
            theme::kTextDim);
    addWorkspace->setBorder(0.0f, 0x00000000);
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

LFNode::Ptr AgentClientPage::createWorkspaceRow(const Workspace& workspace) {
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

    auto icon = makeText(
            "▣",
            14.0f,
            active ? theme::kText : theme::kTextDim);
    row->addChild(icon);

    auto name = makeText(
            workspace.name,
            13.5f,
            active ? theme::kText : theme::kTextDim,
            active ? LFFontWeight::SemiBold : LFFontWeight::Regular);
    name->setFlexShrink(1.0f);
    name->setMaxLines(1);
    row->addChild(name);

    auto path = makeText(
            "(" + workspace.directory + ")",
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

LFNode::Ptr AgentClientPage::createSessionRow(const Session& session) {
    const bool active = session.id == m_store->currentSessionID();
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->setHeight(34.0f);
    row->setPadding(LFLayoutEdge::Left, 34.0f);
    row->setPadding(LFLayoutEdge::Right, 10.0f);
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setSpacing(6.0f);
    row->setBorderRadius(9.0f);
    row->setMargin(LFLayoutEdge::Bottom, 2.0f);
    setRowHover(
            row,
            active ? theme::kHover : 0x00000000,
            theme::kHover);
    row->setOnTap([store = m_store, id = session.id](const LFPoint&) {
        store->selectSession(id);
    });

    auto title = makeText(
            session.title,
            13.0f,
            active ? theme::kText : theme::kTextDim,
            active ? LFFontWeight::Medium : LFFontWeight::Regular);
    title->setFlexGrow(1.0f);
    title->setFlexShrink(1.0f);
    title->setMaxLines(1);
    row->addChild(title);

    if (session.pinnedAt) {
        row->addChild(makeText("•", 14.0f, theme::kTextFaint));
    }
    return row;
}

void AgentClientPage::refreshHeader() {
    clearChildren(m_headerHost);
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->setHeight(theme::kHeaderHeight);
    row->setPadding(LFLayoutEdge::Horizontal, 24.0f);
    row->setGravity(LFAlignment::Start, LFAlignment::Center);
    row->setSpacing(12.0f);
    row->setBackgroundColor(theme::kBackground);
    row->setBorder(1.0f, theme::kBorder);
    m_headerHost->addChild(row);

    const Session* session = m_store->currentSession();
    auto title = makeText(
            session ? session->title : "新会话",
            14.0f,
            theme::kText,
            LFFontWeight::Medium);
    title->setFlexGrow(1.0f);
    title->setFlexShrink(1.0f);
    title->setMaxLines(1);
    row->addChild(title);

    const std::string model = !m_store->health().model.empty()
            ? m_store->health().model
            : (session ? session->model : std::string());
    if (!model.empty()) {
        row->addChild(makeText(model, 11.5f, theme::kTextFaint));
    }
}

void AgentClientPage::refreshThread() {
    clearChildren(m_threadContent);

    if (m_store->loading()) {
        auto loading = makeBlockText(
                "正在连接 EasyCode…",
                15.0f,
                theme::kTextDim);
        loading->setTextHAlign(LFTextHAlign::Center);
        loading->setMargin(LFLayoutEdge::Top, 72.0f);
        m_threadContent->addChild(loading);
        scheduleThreadScrollToBottom();
        return;
    }

    if (!m_store->activeWorkspace()) {
        auto title = makeBlockText(
                "还没有工作区",
                26.0f,
                theme::kText,
                LFFontWeight::SemiBold);
        title->setTextHAlign(LFTextHAlign::Center);
        title->setMargin(LFLayoutEdge::Top, 80.0f);
        m_threadContent->addChild(title);

        auto hint = makeBlockText(
                "先连接 EasyCode 服务，并添加一个工作区。",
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
        auto title = makeBlockText(
                "今天想让我做点什么？",
                28.0f,
                theme::kText,
                LFFontWeight::SemiBold);
        title->setTextHAlign(LFTextHAlign::Center);
        title->setMargin(LFLayoutEdge::Top, 82.0f);
        m_threadContent->addChild(title);

        auto hint = makeBlockText(
                "描述任务、提出问题，或让 Agent 检查当前项目。",
                13.5f,
                theme::kTextFaint);
        hint->setTextHAlign(LFTextHAlign::Center);
        hint->setMargin(LFLayoutEdge::Top, 10.0f);
        m_threadContent->addChild(hint);
        scheduleThreadScrollToBottom();
        return;
    }

    for (const Message& message : m_store->messages()) {
        m_threadContent->addChild(createMessageView(message));
    }
    scheduleThreadScrollToBottom();
}

LFNode::Ptr AgentClientPage::createMessageView(const Message& message) {
    if (message.role == "user") {
        auto row = LFLinear::createHorizontal();
        row->matchParentWidth();
        row->wrapContentHeight();
        row->setGravity(LFAlignment::Start, LFAlignment::Start);
        row->setMargin(LFLayoutEdge::Bottom, 16.0f);

        auto spacer = LFBox::create();
        spacer->setFlexGrow(1.0f);
        spacer->setMinWidth(1.0f);
        row->addChild(spacer);

        auto bubble = LFLinear::createVertical();
        bubble->setWidthPercent(72.0f);
        bubble->wrapContentHeight();
        bubble->setPadding(LFLayoutEdge::Horizontal, 15.0f);
        bubble->setPadding(LFLayoutEdge::Vertical, 9.0f);
        bubble->setSpacing(6.0f);
        bubble->setBackgroundColor(kUserBubble);
        bubble->setBorder(1.0f, theme::kBorder);
        bubble->setBorderRadius(18.0f);
        row->addChild(bubble);

        for (const Content& content : message.content) {
            if (content.type == "text" && !content.text.empty()) {
                bubble->addChild(makeBlockText(
                        content.text,
                        14.0f,
                        theme::kText));
            } else {
                const std::string label = !content.name.empty()
                        ? content.name
                        : (!content.mime.empty()
                                  ? content.mime
                                  : std::string("附件"));
                bubble->addChild(makeBlockText(
                        "附件：" + label,
                        12.5f,
                        theme::kTextDim));
            }
        }
        return row;
    }

    if (message.role != "assistant") {
        std::string text = message.role == "system"
                ? "系统上下文"
                : "上下文已压缩";
        auto notice = makeBlockText(
                text,
                11.5f,
                theme::kTextFaint);
        notice->setTextHAlign(LFTextHAlign::Center);
        notice->setMargin(LFLayoutEdge::Bottom, 12.0f);
        return notice;
    }

    auto messageView = LFLinear::createVertical();
    messageView->matchParentWidth();
    messageView->wrapContentHeight();
    messageView->setSpacing(8.0f);
    messageView->setMargin(LFLayoutEdge::Bottom, 18.0f);

    for (const Part& part : message.parts) {
        messageView->addChild(createAssistantPart(part));
    }
    if (message.parts.empty() && !message.error.empty()) {
        messageView->addChild(makeBlockText(
                message.error,
                13.0f,
                theme::kDanger));
    }
    if (!message.error.empty() && !message.parts.empty()) {
        messageView->addChild(makeBlockText(
                message.error,
                13.0f,
                theme::kDanger));
    }
    if (!message.completedAt && m_store->running()) {
        messageView->addChild(makeBlockText(
                "正在生成…",
                11.5f,
                theme::kTextFaint));
    }
    return messageView;
}

LFNode::Ptr AgentClientPage::createAssistantPart(const Part& part) {
    if (part.type == "text") {
        return part.text.empty()
                ? LFBox::create()
                : createMarkdown(part.text);
    }
    if (part.type == "reasoning") {
        return createReasoningCard(part);
    }
    if (part.type == "tool") {
        return createToolCard(part);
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

LFNode::Ptr AgentClientPage::createReasoningCard(const Part& part) {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    card->setPadding(LFLayoutEdge::Top, 3.0f);
    card->setPadding(LFLayoutEdge::Bottom, 6.0f);
    card->setBorderRadius(9.0f);
    card->setBackgroundColor(theme::kPanel);
    card->setBorder(1.0f, theme::kBorder);

    auto header = makeBlockText(
            ">  思考过程",
            12.0f,
            theme::kTextFaint,
            LFFontWeight::Medium);
    header->setPadding(LFLayoutEdge::Vertical, 5.0f);
    card->addChild(header);

    auto body = makeBlockText(
            part.text,
            12.5f,
            theme::kTextDim);
    body->setPadding(LFLayoutEdge::Bottom, 6.0f);
    body->setVisible(false);
    card->addChild(body);

    auto expanded = std::make_shared<bool>(false);
    card->setOnTap([header, body, expanded](const LFPoint&) {
        *expanded = !*expanded;
        header->setText(*expanded ? "v  思考过程" : ">  思考过程");
        body->setVisible(*expanded);
    });
    return card;
}

LFNode::Ptr AgentClientPage::createToolCard(const Part& part) {
    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setBackgroundColor(theme::kPanel);
    card->setBorder(1.0f, theme::kBorder);
    card->setBorderRadius(10.0f);
    card->setMasksToBounds(true);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->wrapContentHeight();
    header->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    header->setPadding(LFLayoutEdge::Vertical, 9.0f);
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    card->addChild(header);

    const bool pending = part.toolState.status == "pending";
    const bool error = part.toolState.status == "error";
    auto dot = LFBox::create();
    dot->setWidth(7.0f);
    dot->setHeight(7.0f);
    dot->setBorderRadius(4.0f);
    dot->setBackgroundColor(
            pending
                    ? theme::kTextDim
                    : (error ? theme::kDanger : theme::kSuccess));
    header->addChild(dot);

    auto name = makeText(
            part.name.empty() ? "工具" : part.name,
            12.5f,
            theme::kText,
            LFFontWeight::SemiBold);
    name->setMaxLines(1);
    header->addChild(name);

    auto summary = makeText(
            part.inputJson.empty() ? (pending ? "执行中…" : "")
                                   : part.inputJson,
            11.5f,
            theme::kTextFaint);
    summary->setFlexGrow(1.0f);
    summary->setFlexShrink(1.0f);
    summary->setMaxLines(1);
    header->addChild(summary);

    auto chevron = makeText(">", 13.0f, theme::kTextFaint);
    header->addChild(chevron);

    auto body = LFLinear::createVertical();
    body->matchParentWidth();
    body->wrapContentHeight();
    body->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    body->setPadding(LFLayoutEdge::Bottom, 11.0f);
    body->setVisible(false);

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

    auto expanded = std::make_shared<bool>(false);
    header->setOnHoverChange([weakHeader = std::weak_ptr<LFNode>(header)](bool hovered) {
        if (auto target = weakHeader.lock()) {
            target->setBackgroundColor(
                    hovered ? theme::kHover : 0x00000000);
        }
    });
    header->setOnTap([body, chevron, expanded](const LFPoint&) {
        *expanded = !*expanded;
        body->setVisible(*expanded);
        chevron->setText(*expanded ? "v" : ">");
    });
    return card;
}

void AgentClientPage::refreshInteractions() {
    clearChildren(m_interactionHost);
    bool hasContent = false;

    const Session* session = m_store->currentSession();
    if ((m_store->task() ||
         (session && !session->todos.empty())) &&
        m_store->currentSessionID().size() > 0) {
        LFNode::Ptr task = createTaskCard();
        if (task) {
            m_interactionHost->addChild(task);
            hasContent = true;
        }
    }

    for (const PermissionRequest& request : m_store->permissions()) {
        m_interactionHost->addChild(createPermissionCard(request));
        hasContent = true;
    }
    for (const QuestionRequest& request : m_store->questions()) {
        m_interactionHost->addChild(createQuestionCard(request));
        hasContent = true;
    }

    m_interactionHost->setDisplay(
            hasContent ? LFDisplay::Flex : LFDisplay::None);
    m_interactionHost->setVisible(hasContent);
    m_composerHost->setDisplay(
            m_store->questions().empty()
                    ? LFDisplay::Flex
                    : LFDisplay::None);
    m_composerHost->setVisible(m_store->questions().empty());
}

LFNode::Ptr AgentClientPage::createTaskCard() {
    const Session* session = m_store->currentSession();
    const std::optional<TaskState>& task = m_store->task();

    auto card = LFLinear::createVertical();
    card->matchParentWidth();
    card->wrapContentHeight();
    card->setPadding(LFLayoutEdge::All, 12.0f);
    card->setSpacing(6.0f);
    card->setBackgroundColor(theme::kPanel);
    card->setBorder(1.0f, theme::kBorder);
    card->setBorderRadius(11.0f);
    card->setMargin(LFLayoutEdge::Bottom, 10.0f);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->wrapContentHeight();
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(8.0f);
    card->addChild(header);

    std::string title = "任务进度";
    if (task && !task->phase.empty()) title += " · " + task->phase;
    auto heading = makeText(
            title,
            12.5f,
            theme::kText,
            LFFontWeight::SemiBold);
    heading->setFlexGrow(1.0f);
    header->addChild(heading);

    if (task) {
        header->addChild(makeText(
                std::to_string(task->budget.usedSteps) +
                        " / " +
                        std::to_string(task->budget.totalSteps) +
                        " 步",
                11.0f,
                theme::kTextFaint));
        if (!task->contract.goal.empty()) {
            card->addChild(makeBlockText(
                    task->contract.goal,
                    12.0f,
                    theme::kTextDim));
        }
    }

    if (session) {
        for (const Todo& todo : session->todos) {
            std::string marker = "[ ]";
            if (todo.status == "completed") marker = "[x]";
            else if (todo.status == "in_progress") marker = "[>]";
            card->addChild(makeBlockText(
                    marker + "  " + todo.content,
                    11.5f,
                    todo.status == "completed"
                            ? theme::kTextFaint
                            : theme::kTextDim));
        }
    }
    return card;
}

LFNode::Ptr AgentClientPage::createPermissionCard(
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
    allowOnce->setOnClick(
            [store = m_store, id = request.id](LFButton*) {
                store->replyPermission(id, "once");
            });
    actions->addChild(allowOnce);

    if (!request.save.empty()) {
        auto always = makeButton("总是允许");
        always->setOnClick(
                [store = m_store, id = request.id](LFButton*) {
                    store->replyPermission(id, "always");
                });
        actions->addChild(always);
    }

    auto reject = makeButton(
            "拒绝",
            32.0f,
            theme::kBackground,
            theme::kDanger);
    reject->setBorder(1.0f, 0xFFF0CFCF);
    reject->setOnClick(
            [store = m_store, id = request.id](LFButton*) {
                store->replyPermission(id, "reject", "用户拒绝了该操作");
            });
    actions->addChild(reject);
    return card;
}

LFNode::Ptr AgentClientPage::createQuestionCard(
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

        std::vector<std::shared_ptr<LFText>> optionTexts;
        std::vector<std::shared_ptr<LFNode>> optionRows;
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

            std::string label = "[ ]  " + option.label;
            if (!option.description.empty()) {
                label += "\n" + option.description;
            }
            auto text = makeBlockText(
                    label,
                    12.5f,
                    theme::kText);
            row->addChild(text);
            optionTexts.push_back(text);
            optionRows.push_back(row);

            item->addChild(row);
        }

        auto custom = LFInput::create();
        custom->matchParentWidth();
        custom->setHeight(34.0f);
        custom->setFontSize(12.5f);
        custom->setPlaceholder("也可以直接输入其他答案");
        custom->setTextColor(theme::kText);
        custom->setPlaceholderColor(theme::kTextFaint);
        custom->setBackgroundColor(theme::kBackground);
        custom->setBorderRadius(8.0f);
        custom->setOnChange(
                [draft,
                 multiple = question.multiple,
                 optionTexts,
                 optionRows,
                 options = question.options](
                        const std::string& value) {
                    draft->custom = value;
                    if (!multiple && !trimmed(value).empty()) {
                        draft->selected.clear();
                        for (size_t index = 0; index < optionTexts.size(); ++index) {
                            std::string label = "[ ]  " + options[index].label;
                            if (!options[index].description.empty()) {
                                label += "\n" + options[index].description;
                            }
                            optionTexts[index]->setText(label);
                            optionRows[index]->setBackgroundColor(0xB3FFFFFF);
                        }
                    }
                });
        item->addChild(custom);

        // Rebind option taps to the custom input once it exists.
        for (size_t rowIndex = 0; rowIndex < optionRows.size(); ++rowIndex) {
            const std::string label = question.options[rowIndex].label;
            optionRows[rowIndex]->setOnTap(
                    [draft,
                     label,
                     multiple = question.multiple,
                     custom,
                     optionTexts,
                     optionRows,
                     options = question.options](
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
                            custom->setText("");
                        }
                        for (size_t index = 0;
                             index < optionTexts.size();
                             ++index) {
                            const bool selected =
                                    std::find(
                                            draft->selected.begin(),
                                            draft->selected.end(),
                                            options[index].label) !=
                                    draft->selected.end();
                            std::string next = selected ? "[x]  " : "[ ]  ";
                            next += options[index].label;
                            if (!options[index].description.empty()) {
                                next += "\n" +
                                        options[index].description;
                            }
                            optionTexts[index]->setText(next);
                            optionRows[index]->setBackgroundColor(
                                    selected
                                            ? theme::kBackground
                                            : 0xB3FFFFFF);
                        }
                    });
        }
    }

    auto errorText = makeBlockText(
            "请回答全部问题",
            11.5f,
            theme::kDanger);
    errorText->setVisible(false);
    card->addChild(errorText);

    auto actions = LFLinear::createHorizontal();
    actions->matchParentWidth();
    actions->wrapContentHeight();
    actions->setGravity(LFAlignment::End, LFAlignment::Center);
    actions->setSpacing(8.0f);
    card->addChild(actions);

    auto stop = makeButton(
            "停止任务",
            32.0f,
            theme::kBackground,
            theme::kDanger);
    stop->setBorder(1.0f, 0xFFF0CFCF);
    stop->setOnClick([store = m_store](LFButton*) {
        store->interrupt();
    });
    actions->addChild(stop);

    auto submit = makeButton(
            "提交回答",
            32.0f,
            theme::kText,
            0xFFFFFFFF);
    submit->setBorder(0.0f, 0x00000000);
    submit->setOnClick(
            [store = m_store,
             requestID = request.id,
             questions = request.questions,
             drafts,
             errorText](LFButton*) {
                std::vector<QuestionAnswer> answers;
                for (size_t index = 0; index < questions.size(); ++index) {
                    const auto& draft = *drafts->at(index);
                    const std::string custom = trimmed(draft.custom);
                    if (draft.selected.empty() && custom.empty()) {
                        errorText->setVisible(true);
                        return;
                    }
                    QuestionAnswer answer;
                    answer.questionID = questions[index].id;
                    answer.selected = draft.selected;
                    answer.custom = custom;
                    answers.push_back(std::move(answer));
                }
                errorText->setVisible(false);
                store->replyQuestion(requestID, answers);
            });
    actions->addChild(submit);
    return card;
}

void AgentClientPage::refreshComposer() {
    if (!m_modelDropdown || !m_profileDropdown || !m_reasoningDropdown) {
        return;
    }
    m_updatingDropdowns = true;

    const bool enabled = !m_store->configurationLocked();

    m_modelOptionIDs.clear();
    std::vector<std::string> modelOptions;
    if (m_store->modelConfigs().empty()) {
        m_modelOptionIDs.push_back("");
        modelOptions.push_back("请选择模型配置");
    } else {
        for (const ModelConfigSummary& config : m_store->modelConfigs()) {
            m_modelOptionIDs.push_back(config.id);
            modelOptions.push_back(config.name.empty() ? config.model : config.name);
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
    m_modelDropdown->setEnabled(enabled && !m_store->modelConfigs().empty());

    m_profileOptionIDs.clear();
    std::vector<std::string> profileOptions;
    if (m_store->promptProfiles().empty()) {
        m_profileOptionIDs.push_back("coding");
        profileOptions.push_back("编程");
    } else {
        for (const PromptProfileSummary& profile : m_store->promptProfiles()) {
            m_profileOptionIDs.push_back(profile.id);
            profileOptions.push_back(
                    profile.id == "coding"
                            ? profile.name + "（默认）"
                            : profile.name);
        }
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
    m_reasoningOptions.push_back("");
    std::vector<std::string> efforts;
    for (const std::string& effort : m_store->availableReasoningEfforts()) {
        m_reasoningOptions.push_back(effort);
        efforts.push_back(effortLabel(effort));
    }
    if (m_reasoningOptions.size() == 1) {
        m_reasoningOptions.clear();
        m_reasoningDropdown->setOptions({});
        m_reasoningDropdown->setEnabled(false);
        m_reasoningDropdown->setDisplay(LFDisplay::None);
        m_reasoningDropdown->setVisible(false);
    } else {
        std::vector<std::string> labels;
        labels.push_back("默认思考");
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

    m_updatingDropdowns = false;
    m_stopButton->setDisplay(
            m_store->running() ? LFDisplay::Flex : LFDisplay::None);
    m_stopButton->setVisible(m_store->running());
    m_stopButton->setEnabled(m_store->running());
    m_input->setPlaceholder(
            m_store->promptProfiles().empty() &&
                            !m_store->loading()
                    ? "发消息…（Enter 发送，Shift+Enter 换行）"
                    : "发消息…（Enter 发送，Shift+Enter 换行）");
    updateSendEnabled();
}

void AgentClientPage::updateSendEnabled() {
    if (!m_sendButton || !m_input) return;
    const bool hasText = !trimmed(m_input->getText()).empty();
    const bool canSend =
            hasText &&
            !m_store->submitting() &&
            !m_store->loading() &&
            m_store->activeWorkspace() != nullptr;
    m_sendButton->setEnabled(canSend);
    m_sendButton->setBackgroundColor(
            LFButtonState::Normal,
            canSend ? theme::kText : theme::kBorderStrong);
    m_sendButton->setBackgroundColor(
            LFButtonState::Disabled,
            canSend ? theme::kText : theme::kTextFaint);
}

void AgentClientPage::submitCurrentInput() {
    if (!m_input || m_store->submitting() || !m_store->activeWorkspace()) {
        return;
    }
    const std::string text = m_input->getText();
    if (trimmed(text).empty()) return;

    std::weak_ptr<AgentClientPage> weak = weak_from_this();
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

void AgentClientPage::refreshStatus() {
    clearChildren(m_statusHost);

    auto line = LFBox::create();
    line->matchParentWidth();
    line->setHeight(1.0f);
    line->setBackgroundColor(theme::kBorder);
    m_statusHost->addChild(line);

    auto status = LFLinear::createHorizontal();
    status->matchParentWidth();
    status->wrapContentHeight();
    status->setPadding(LFLayoutEdge::Horizontal, theme::kContentPadding);
    status->setPadding(LFLayoutEdge::Vertical, 10.0f);
    status->setGravity(LFAlignment::Start, LFAlignment::Center);
    status->setSpacing(9.0f);
    m_statusHost->addChild(status);

    const bool error = !m_store->error().empty();
    const uint32_t tone = error
            ? theme::kDanger
            : (m_store->connected() ? theme::kSuccess : theme::kWarning);

    auto dot = LFBox::create();
    dot->setWidth(8.0f);
    dot->setHeight(8.0f);
    dot->setBorderRadius(4.0f);
    dot->setBackgroundColor(tone);
    status->addChild(dot);

    auto detail = LFLinear::createVertical();
    detail->setFlexGrow(1.0f);
    detail->setFlexShrink(1.0f);
    detail->wrapContentHeight();
    detail->setSpacing(1.0f);
    status->addChild(detail);

    std::string connection;
    if (m_store->loading()) {
        connection = "正在连接 EasyCode…";
    } else if (error) {
        connection = m_store->error();
    } else if (m_store->connected()) {
        connection = "已连接";
    } else {
        connection = "等待事件流";
    }
    auto primary = makeBlockText(
            connection,
            11.5f,
            error ? theme::kDanger : theme::kTextDim,
            LFFontWeight::Medium);
    primary->setMaxLines(2);
    detail->addChild(primary);

    const auto usage = m_store->contextUsage();
    const long long window = m_store->health().contextWindow;
    std::string contextLine = "上下文 ";
    if (usage) {
        contextLine += formatTokens(usage->total());
        if (window > 0) {
            contextLine += " / " + formatTokens(window);
            contextLine += "（" +
                    std::to_string(static_cast<int>(
                            std::round(
                                    100.0 *
                                    static_cast<double>(usage->total()) /
                                    static_cast<double>(window)))) +
                    "%）";
        }
    } else {
        contextLine += window > 0 ? "— / " + formatTokens(window) : "—";
    }
    if (!m_store->compactionNote().empty()) {
        contextLine += " · " + m_store->compactionNote();
    }
    detail->addChild(makeBlockText(
            contextLine,
            10.5f,
            theme::kTextFaint));

    auto settings = makeButton(
            "设置",
            28.0f,
            0x00000000,
            theme::kTextDim);
    settings->setBorder(0.0f, 0x00000000);
    settings->setOnClick([weak = weak_from_this()](LFButton*) {
        if (auto self = weak.lock()) self->showSettings();
    });
    status->addChild(settings);
}

void AgentClientPage::showSettings() {
    if (!m_settingsOverlay) {
        m_settingsOverlay = LFOverlay::create();
        m_settingsOverlay->setModal(true);
        m_settingsOverlay->setDismissOnBarrierTap(true);
        m_settingsOverlay->setBarrierColor(0x7309090B);
    }

    auto panel = LFLinear::createVertical();
    panel->setWidth(520.0f);
    panel->wrapContentHeight();
    panel->setPadding(LFLayoutEdge::All, 24.0f);
    panel->setSpacing(12.0f);
    panel->setBackgroundColor(theme::kBackground);
    panel->setBorder(1.0f, theme::kBorderStrong);
    panel->setBorderRadius(16.0f);
    panel->setShadow(0.0f, 8.0f, 30.0f, 0.0f, 0x1F000000);

    panel->addChild(makeBlockText(
            "连接与工作区",
            20.0f,
            theme::kText,
            LFFontWeight::SemiBold));
    panel->addChild(makeBlockText(
            "客户端通过 EasyCode Server 的 HTTP + SSE 接口通信。",
            12.5f,
            theme::kTextDim));

    panel->addChild(makeBlockText(
            "服务地址",
            12.0f,
            theme::kTextDim,
            LFFontWeight::Medium));
    auto baseUrlInput = LFInput::create();
    baseUrlInput->matchParentWidth();
    baseUrlInput->setHeight(38.0f);
    baseUrlInput->setText(m_store->baseUrl());
    baseUrlInput->setPlaceholder("http://127.0.0.1:58984");
    panel->addChild(baseUrlInput);

    panel->addChild(makeBlockText(
            "访问令牌",
            12.0f,
            theme::kTextDim,
            LFFontWeight::Medium));
    auto tokenInput = LFInput::create();
    tokenInput->matchParentWidth();
    tokenInput->setHeight(38.0f);
    tokenInput->setText(m_store->token());
    tokenInput->setPasswordMode(true);
    tokenInput->setPlaceholder("未配置令牌时留空");
    panel->addChild(tokenInput);

    auto divider = LFBox::create();
    divider->matchParentWidth();
    divider->setHeight(1.0f);
    divider->setBackgroundColor(theme::kBorder);
    divider->setMargin(LFLayoutEdge::Vertical, 3.0f);
    panel->addChild(divider);

    panel->addChild(makeBlockText(
            "添加工作区",
            13.0f,
            theme::kText,
            LFFontWeight::SemiBold));
    panel->addChild(makeBlockText(
            "目录必须存在于运行 EasyCode Server 的机器上。",
            11.5f,
            theme::kTextFaint));

    auto workspaceRow = LFLinear::createHorizontal();
    workspaceRow->matchParentWidth();
    workspaceRow->wrapContentHeight();
    workspaceRow->setGravity(LFAlignment::Start, LFAlignment::Center);
    workspaceRow->setSpacing(8.0f);
    panel->addChild(workspaceRow);

    auto workspaceInput = LFInput::create();
    workspaceInput->setFlexGrow(1.0f);
    workspaceInput->setFlexShrink(1.0f);
    workspaceInput->setHeight(38.0f);
    workspaceInput->setPlaceholder("/Users/you/project");
    workspaceRow->addChild(workspaceInput);

    auto addWorkspaceButton = makeButton(
            "添加",
            38.0f,
            theme::kPanel,
            theme::kText);
    workspaceRow->addChild(addWorkspaceButton);

    auto workspaceHint = makeBlockText(
            "",
            11.5f,
            theme::kTextFaint);
    workspaceHint->setVisible(false);
    panel->addChild(workspaceHint);

    std::weak_ptr<AgentClientPage> weak = weak_from_this();
    addWorkspaceButton->setOnClick(
            [weak, workspaceInput, workspaceHint](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                const std::string directory = trimmed(workspaceInput->getText());
                if (directory.empty()) {
                    workspaceHint->setText("请输入工作区目录");
                    workspaceHint->setTextColor(theme::kDanger);
                    workspaceHint->setVisible(true);
                    return;
                }
                workspaceHint->setText("正在添加…");
                workspaceHint->setTextColor(theme::kTextFaint);
                workspaceHint->setVisible(true);
                self->m_store->addWorkspace(
                        directory,
                        [workspaceHint](bool ok) {
                            workspaceHint->setText(
                                    ok ? "工作区已添加" : "添加失败");
                            workspaceHint->setTextColor(
                                    ok ? theme::kSuccess : theme::kDanger);
                            workspaceHint->setVisible(true);
                        });
            });

    auto actions = LFLinear::createHorizontal();
    actions->matchParentWidth();
    actions->wrapContentHeight();
    actions->setGravity(LFAlignment::End, LFAlignment::Center);
    actions->setSpacing(8.0f);
    panel->addChild(actions);

    auto cancel = makeButton("取消");
    std::weak_ptr<LFOverlay> weakOverlay = m_settingsOverlay;
    cancel->setOnClick([weakOverlay](LFButton*) {
        if (auto overlay = weakOverlay.lock()) overlay->dismiss();
    });
    actions->addChild(cancel);

    auto save = makeButton(
            "保存并连接",
            32.0f,
            theme::kText,
            0xFFFFFFFF);
    save->setBorder(0.0f, 0x00000000);
    save->setOnClick(
            [weak, weakOverlay, baseUrlInput, tokenInput](LFButton*) {
                auto self = weak.lock();
                if (!self) return;
                const std::string baseUrl = trimmed(baseUrlInput->getText());
                if (baseUrl.empty()) {
                    baseUrlInput->setPlaceholder("服务地址不能为空");
                    return;
                }
                if (auto overlay = weakOverlay.lock()) overlay->dismiss();
                self->m_store->reconnect(baseUrl, tokenInput->getText());
            });
    actions->addChild(save);

    m_settingsOverlay->show(panel, LFBoxAlign::Center);
}

} // namespace agent_client
