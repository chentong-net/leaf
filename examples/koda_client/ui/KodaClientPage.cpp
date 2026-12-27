#include "KodaClientPage.h"

#include "AgentSettingsPanel.h"
#include "AgentPromptProfilesPanel.h"
#include "AgentTheme.h"
#include "ClipboardPlugin.h"
#include "KodaUI.h"
#include "event/LFEventDispatcher.h"
#include "view/base/LFNavigator.h"
#include "text/LFTextLayout.h"

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <utility>

namespace koda_client {

namespace {

constexpr double kStreamingRefreshInterval = 0.05;
constexpr float kHairlineHeight = 1.0f;
constexpr float kStatusDotSize = 6.0f;
constexpr float kInteractionMaxHeight = 420.0f;
constexpr float kDropdownTextPadding = 22.0f;

using namespace ui;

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

float compactDropdownWidth(
        const std::string& text,
        float minimum,
        float maximum,
        float fontSize = 12.0f) {
    float nonAscii = 0.0f;
    for (unsigned char character : text) {
        if (character != 0 && (character & 0xC0u) != 0x80u) {
            if (character >= 0x80u) nonAscii += 1.0f;
        }
    }
    const float graphemes = static_cast<float>(LFGraphemeCount(text));
    const float ascii = std::max(0.0f, graphemes - nonAscii);
    const float contentWidth =
            (ascii * 0.62f + nonAscii) * fontSize;
    return std::clamp(
            std::ceil(contentWidth + kDropdownTextPadding),
            minimum,
            maximum);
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
        dropdown->setCornerRadius(10.0f);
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
    configureDropdown(
            m_modelDropdown,
            compactDropdownWidth("模型配置", 88.0f, 132.0f));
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
    configureDropdown(
            m_profileDropdown,
            compactDropdownWidth("提示配置", 52.0f, 112.0f));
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
    configureDropdown(
            m_reasoningDropdown,
            compactDropdownWidth("思考强度", 56.0f, 104.0f));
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
    if (!modelOptions.empty()) {
        const size_t modelIndex = static_cast<size_t>(
                std::max(0, m_modelDropdown->getSelectedIndex()));
        m_modelDropdown->setWidth(compactDropdownWidth(
                modelOptions[std::min(modelIndex, modelOptions.size() - 1)],
                88.0f,
                132.0f));
    }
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
    if (!profileOptions.empty()) {
        const size_t profileIndex = static_cast<size_t>(
                std::max(0, m_profileDropdown->getSelectedIndex()));
        m_profileDropdown->setWidth(compactDropdownWidth(
                profileOptions[std::min(
                        profileIndex,
                        profileOptions.size() - 1)],
                52.0f,
                112.0f));
    }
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
        const size_t reasoningIndex = static_cast<size_t>(
                std::max(0, m_reasoningDropdown->getSelectedIndex()));
        m_reasoningDropdown->setWidth(compactDropdownWidth(
                labels[std::min(reasoningIndex, labels.size() - 1)],
                56.0f,
                104.0f));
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
            canSend ? theme::kAccentSoft : theme::kHover);
    m_sendButton->setBackgroundColor(
            LFButtonState::Pressed,
            theme::kBorderStrong);
    m_sendButton->setBackgroundColor(
            LFButtonState::Disabled,
            theme::kHover);
    m_sendButton->setTextColor(theme::kText);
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
    } else if (m_store->connected() || m_store->serverConnected()) {
        connection = "已连接";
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
    if (m_mobile) {
        if (auto page = m_page.lock()) {
            AgentSettingsPanel::pushMobileOverview(
                    page->getNavigator(),
                    m_store);
        }
        return;
    }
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
    if (m_mobile) {
        if (auto page = m_page.lock()) {
            AgentPromptProfilesPanel::pushMobileList(
                    page->getNavigator(),
                    m_store);
        }
        return;
    }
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
