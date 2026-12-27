#include "AgentSettingsPanel.h"

#include "AgentTheme.h"
#include "KodaSettingsUI.h"
#include "KodaUI.h"
#include "LFCheckbox.h"
#include "LFEngine.h"
#include "view/base/LFInput.h"
#include "view/base/LFNavigator.h"
#include "view/base/LFPage.h"
#include "view/base/LFTextArea.h"
#include "view/layout/LFGrid.h"
#include "view/layout/LFLinear.h"
#include "view/wrapped/LFButton.h"
#include "view/wrapped/LFScrollView.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <sstream>
#include <unordered_set>
#include <utility>

namespace koda_client {

using namespace settings_ui;
using namespace ui;

class AgentSettingsPanel::RoutePage final : public LFPage {
public:
    explicit RoutePage(std::shared_ptr<AgentSettingsPanel> controller)
            : m_controller(std::move(controller)) {
        initPageStyle();
        setBackgroundColor(theme::kBackground);
    }

    void onAppear() override {
        if (m_controller) m_controller->pageAppeared();
    }

private:
    std::shared_ptr<AgentSettingsPanel> m_controller;
};

std::shared_ptr<AgentSettingsPanel> AgentSettingsPanel::create(
        std::shared_ptr<KodaClientStore> store,
        bool mobile,
        std::function<void()> onDismiss) {
    return std::shared_ptr<AgentSettingsPanel>(
            new AgentSettingsPanel(
                    std::move(store),
                    mobile,
                    std::move(onDismiss)));
}

AgentSettingsPanel::AgentSettingsPanel(
        std::shared_ptr<KodaClientStore> store,
        bool mobile,
        std::function<void()> onDismiss)
    : m_store(std::move(store))
    , m_mobile(mobile)
    , m_onDismiss(std::move(onDismiss)) {
}

void AgentSettingsPanel::pushMobileOverview(
        const std::shared_ptr<LFNavigator>& navigator,
        std::shared_ptr<KodaClientStore> store) {
    if (!navigator || !store) return;
    auto controller = create(std::move(store), true);
    controller->m_pageMode = true;
    controller->m_mobilePage = MobilePage::Overview;
    controller->m_loading = true;
    controller->m_navigator = navigator;
    auto page = std::make_shared<RoutePage>(controller);
    controller->m_pageHost = page;
    controller->rebuild();
    navigator->push(page, true);
}

void AgentSettingsPanel::pushMobileModelEditor(
        const std::shared_ptr<LFNavigator>& navigator,
        std::shared_ptr<KodaClientStore> store,
        const std::string& configID,
        bool createNew) {
    if (!navigator || !store) return;
    auto controller = create(std::move(store), true);
    controller->m_pageMode = true;
    controller->m_mobilePage = MobilePage::ModelEdit;
    controller->m_pendingCreate = createNew;
    controller->m_pendingConfigID = configID;
    controller->m_selectedID = createNew ? std::string() : configID;
    controller->m_loading = true;
    controller->m_navigator = navigator;
    auto page = std::make_shared<RoutePage>(controller);
    controller->m_pageHost = page;
    controller->rebuild();
    navigator->push(page, true);
}

void AgentSettingsPanel::show() {
    m_pageMode = false;
    if (!m_overlay) {
        m_overlay = LFOverlay::create();
        m_overlay->setModal(true);
        m_overlay->setDismissOnBarrierTap(true);
        m_overlay->setBarrierColor(kModalBarrier);
        m_overlay->setOnDismiss([weak = weak_from_this()]() {
            if (auto self = weak.lock()) {
                if (self->m_onDismiss) self->m_onDismiss();
            }
        });
    }
    m_loading = true;
    m_feedback.reset();
    m_feedbackText.clear();
    m_feedbackError = false;
    m_testFeedback.reset();
    m_mobilePage = MobilePage::Overview;
    rebuild();
    reload();
}

void AgentSettingsPanel::pageAppeared() {
    if (!m_pageMode) return;
    if (m_mobilePage == MobilePage::Overview) {
        reload();
        return;
    }
    if (m_pageInitialized) return;
    m_pageInitialized = true;
    if (m_pendingCreate) {
        beginCreate();
    } else {
        selectModelConfig(m_pendingConfigID);
    }
}

bool AgentSettingsPanel::isActive() const {
    if (m_pageMode) return !m_pageHost.expired();
    return m_overlay && m_overlay->isShowing();
}

void AgentSettingsPanel::dismissOrPop() {
    if (m_pageMode) {
        auto page = m_pageHost.lock();
        auto navigator = m_navigator.lock();
        if (page && navigator && navigator->getCurrentPage() == page) {
            navigator->pop(true);
        }
        return;
    }
    if (m_overlay) m_overlay->dismiss();
}

void AgentSettingsPanel::mountPageRoot(
        const std::shared_ptr<LFLinear>& root) {
    auto page = m_pageHost.lock();
    if (!page || !root) return;
    const auto children = page->getChildren();
    for (const LFNode::Ptr& child : children) {
        page->removeChild(child);
    }
    page->addChild(root);
}

void AgentSettingsPanel::reload() {
    std::weak_ptr<AgentSettingsPanel> weak = weak_from_this();
    m_store->refreshModelConfigs(
            [weak](bool ok, const std::string& message) mutable {
                auto self = weak.lock();
                if (!self || !self->isActive()) {
                    return;
                }
                self->m_loading = false;
                if (!ok) {
                    self->m_feedbackText = message;
                    self->m_feedbackError = true;
                    self->rebuild();
                    return;
                }
                if (self->m_pageMode && self->m_mobile &&
                    self->m_mobilePage == MobilePage::Overview) {
                    self->rebuild();
                    return;
                }
                if (self->m_store->modelConfigs().empty()) {
                    self->beginCreate();
                    return;
                }
                const std::string selected =
                        self->m_store->modelConfigID();
                const bool exists = std::any_of(
                        self->m_store->modelConfigs().begin(),
                        self->m_store->modelConfigs().end(),
                        [&selected](const ModelConfigSummary& config) {
                            return config.id == selected;
                        });
                self->selectModelConfig(
                        exists
                                ? selected
                                : self->m_store->modelConfigs().front().id);
            });
}

void AgentSettingsPanel::selectModelConfig(
        const std::string& configID) {
    m_selectedID = configID;
    m_loading = true;
    m_feedback.reset();
    m_feedbackText.clear();
    m_feedbackError = false;
    m_testFeedback.reset();
    rebuild();

    std::weak_ptr<AgentSettingsPanel> weak = weak_from_this();
    m_store->loadModelConfig(
            configID,
            [weak](bool ok,
                   const ModelConfigDetail& config,
                   const std::string& message) mutable {
                auto self = weak.lock();
                if (!self || !self->isActive()) {
                    return;
                }
                self->m_loading = false;
                if (!ok) {
                    self->m_feedbackText = message;
                    self->m_feedbackError = true;
                } else {
                    self->applyModelConfig(config);
                }
                self->rebuild();
            });
}

void AgentSettingsPanel::beginCreate() {
    m_selectedID.clear();
    m_form = {};
    m_hasApiKey = false;
    m_hasExtraHeaders = false;
    m_hasWebSearchApiKey = false;
    m_hasWebFetchApiKey = false;
    m_loading = false;
    m_feedback.reset();
    m_feedbackText.clear();
    m_feedbackError = false;
    m_testFeedback.reset();
    m_mobilePage = MobilePage::ModelEdit;
    rebuild();
}

void AgentSettingsPanel::applyModelConfig(
        const ModelConfigDetail& config) {
    m_selectedID = config.id;
    m_form.name = config.name;
    m_form.baseUrl = config.baseUrl;
    m_form.model = config.model;
    m_form.contextWindow = std::to_string(config.contextWindow);
    m_form.maxOutputTokens = std::to_string(config.maxOutputTokens);
    m_form.temperature = config.temperature
            ? [&config]() {
                  std::ostringstream output;
                  output << *config.temperature;
                  return output.str();
              }()
            : std::string();
    m_form.apiKey.clear();
    m_form.clearApiKey = false;
    m_form.extraHeaders.clear();
    m_form.clearExtraHeaders = false;
    m_form.webSearchProvider = config.webSearchProvider;
    m_form.webSearchApiKey.clear();
    m_form.clearWebSearchApiKey = false;
    m_form.webFetchProvider = config.webFetchProvider;
    m_form.webFetchApiKey.clear();
    m_form.clearWebFetchApiKey = false;
    m_form.webTimeoutMs = std::to_string(config.webTimeoutMs);
    m_form.webMaxResponseBytes =
            std::to_string(config.webMaxResponseBytes);
    m_form.supportedReasoningEfforts =
            config.supportedReasoningEfforts;
    m_hasApiKey = config.hasApiKey;
    m_hasExtraHeaders = config.hasExtraHeaders;
    m_hasWebSearchApiKey = config.hasWebSearchApiKey;
    m_hasWebFetchApiKey = config.hasWebFetchApiKey;
}

void AgentSettingsPanel::updateFeedback(
        const std::string& message,
        bool error) {
    m_feedbackText = message;
    m_feedbackError = error;
    if (!m_feedback) return;
    m_feedback->setText(message);
    m_feedback->setTextColor(error ? theme::kDanger : theme::kSuccess);
}

ModelConfigDraft AgentSettingsPanel::draftFromForm() const {
    ModelConfigDraft draft;
    draft.name = trimmed(m_form.name);
    draft.baseUrl = trimmed(m_form.baseUrl);
    draft.model = trimmed(m_form.model);
    try {
        draft.contextWindow = std::stoll(m_form.contextWindow);
        draft.maxOutputTokens = std::stoll(m_form.maxOutputTokens);
        draft.webTimeoutMs = std::stoll(m_form.webTimeoutMs);
        draft.webMaxResponseBytes =
                std::stoll(m_form.webMaxResponseBytes);
    } catch (...) {
        draft.contextWindow = 0;
        draft.maxOutputTokens = 0;
        draft.webTimeoutMs = 0;
        draft.webMaxResponseBytes = 0;
    }
    const std::string temperature = trimmed(m_form.temperature);
    if (!temperature.empty()) {
        try {
            const double value = std::stod(temperature);
            if (std::isfinite(value)) draft.temperature = value;
        } catch (...) {
        }
    }
    draft.supportedReasoningEfforts =
            m_form.supportedReasoningEfforts;
    draft.apiKey = trimmed(m_form.apiKey);
    draft.clearApiKey = m_form.clearApiKey;
    draft.extraHeaders = trimmed(m_form.extraHeaders);
    draft.clearExtraHeaders = m_form.clearExtraHeaders;
    draft.webSearchProvider = m_form.webSearchProvider;
    draft.webSearchApiKey = trimmed(m_form.webSearchApiKey);
    draft.clearWebSearchApiKey = m_form.clearWebSearchApiKey;
    draft.webFetchProvider = m_form.webFetchProvider;
    draft.webFetchApiKey = trimmed(m_form.webFetchApiKey);
    draft.clearWebFetchApiKey = m_form.clearWebFetchApiKey;
    return draft;
}

bool AgentSettingsPanel::validate(ModelConfigDraft& draft) const {
    if (draft.name.empty() ||
        draft.baseUrl.empty() ||
        draft.model.empty() ||
        draft.contextWindow <= 0 ||
        draft.maxOutputTokens <= 0 ||
        draft.webTimeoutMs <= 0 ||
        draft.webTimeoutMs > 120000 ||
        draft.webMaxResponseBytes <= 0 ||
        draft.webMaxResponseBytes > 32 * 1024 * 1024) {
        return false;
    }
    const std::string temperature = trimmed(m_form.temperature);
    if (!temperature.empty() && !draft.temperature) return false;
    return true;
}

void AgentSettingsPanel::save() {
    if (m_saving || m_loading) return;
    ModelConfigDraft draft = draftFromForm();
    if (!validate(draft)) {
        updateFeedback(
                "请填写有效的名称、接口地址、模型 ID 和数值配置",
                true);
        return;
    }
    m_saving = true;
    if (m_saveButton) m_saveButton->setEnabled(false);
    updateFeedback("正在保存配置…", false);

    std::weak_ptr<AgentSettingsPanel> weak = weak_from_this();
    m_store->saveModelConfig(
            m_selectedID,
            draft,
            [weak](bool ok,
                   const ModelConfigDetail& config,
                   const std::string& message) mutable {
                auto self = weak.lock();
                if (!self) return;
                self->m_saving = false;
                if (!ok) {
                    if (self->m_saveButton) {
                        self->m_saveButton->setEnabled(true);
                    }
                    self->updateFeedback(message, true);
                    return;
                }
                self->applyModelConfig(config);
                self->m_feedbackText = "配置已保存并立即生效";
                self->m_feedbackError = false;
                self->rebuild();
            });
}

void AgentSettingsPanel::testConnection() {
    if (m_testing || m_loading) return;
    ModelConfigDraft draft = draftFromForm();
    if (!validate(draft)) {
        if (m_testFeedback) {
            m_testFeedback->setText("测试前请填写有效的模型配置");
            m_testFeedback->setTextColor(theme::kDanger);
        }
        return;
    }
    m_testing = true;
    if (m_testFeedback) {
        m_testFeedback->setText("正在测试模型连接…");
        m_testFeedback->setTextColor(theme::kTextDim);
    }

    std::weak_ptr<AgentSettingsPanel> weak = weak_from_this();
    m_store->testModelConfig(
            m_selectedID,
            draft,
            [weak](bool requestOK,
                   const ModelConnectionTestResult& result,
                   const std::string& message) mutable {
                auto self = weak.lock();
                if (!self) return;
                self->m_testing = false;
                if (!self->m_testFeedback) return;
                if (!requestOK) {
                    self->m_testFeedback->setText(message);
                    self->m_testFeedback->setTextColor(theme::kDanger);
                    return;
                }
                if (result.ok) {
                    self->m_testFeedback->setText(
                            "连接成功，用时 " +
                            std::to_string(result.latencyMs) +
                            "ms");
                    self->m_testFeedback->setTextColor(theme::kSuccess);
                } else {
                    self->m_testFeedback->setText(
                            result.message.empty()
                                    ? "连接测试失败"
                                    : result.message);
                    self->m_testFeedback->setTextColor(theme::kDanger);
                }
            });
}

void AgentSettingsPanel::addWorkspace(
        const std::string& directory,
        const std::shared_ptr<LFText>& status) {
    if (trimmed(directory).empty()) {
        if (status) {
            status->setText("请输入工作区目录");
            status->setTextColor(theme::kDanger);
        }
        return;
    }
    if (status) {
        status->setText("正在添加工作区…");
        status->setTextColor(theme::kTextDim);
    }
    std::weak_ptr<KodaClientStore> weakStore = m_store;
    std::weak_ptr<LFText> weakStatus = status;
    m_store->addWorkspace(
            trimmed(directory),
            [weakStore, weakStatus](bool ok) {
                auto target = weakStatus.lock();
                if (!target) return;
                if (ok) {
                    target->setText("工作区已添加");
                    target->setTextColor(theme::kSuccess);
                    return;
                }
                std::string message = "添加工作区失败";
                if (auto store = weakStore.lock()) {
                    if (!store->error().empty()) {
                        message = store->error();
                    }
                }
                target->setText(message);
                target->setTextColor(theme::kDanger);
            });
}

void AgentSettingsPanel::rebuildMobileOverview() {
    if (!isActive()) return;
    const float windowWidth =
            LFEngine::getInstance().getWindowWidth();
    const float windowHeight =
            LFEngine::getInstance().getWindowHeight();
    auto panel = LFLinear::createVertical();
    panel->setFocusable(true);
    panel->setWidth(windowWidth);
    panel->setHeight(windowHeight);
    panel->setBackgroundColor(theme::kBackground);

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->setHeight(56.0f);
    header->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setSpacing(10.0f);
    header->setBackgroundColor(theme::kPanel);
    panel->addChild(header);

    auto back = makeIconButton(
            "icon_arrow_back.png",
            36.0f,
            19.0f,
            theme::kHover,
            theme::kBorder,
            theme::kBorder,
            9.0f);
    back->setOnClick([weak = weak_from_this()](LFButton*) {
        if (auto self = weak.lock()) self->dismissOrPop();
    });
    header->addChild(back);

    auto title = makeText(
            "设置",
            18.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    title->setFlexGrow(1.0f);
    header->addChild(title);

    auto create = makeSettingsButton(
            "新建模型配置",
            36.0f,
            theme::kAccentSoft,
            theme::kText);
    create->setBorder(0.0f, theme::kBorder);
    create->setBorderRadius(10.0f);
    create->setFontSize(12.0f);
    create->setOnClick([weak = weak_from_this()](LFButton*) {
        auto self = weak.lock();
        if (!self) return;
        pushMobileModelEditor(
                self->m_navigator.lock(),
                self->m_store,
                {},
                true);
    });
    header->addChild(create);

    auto headerDivider = LFBox::create();
    headerDivider->matchParentWidth();
    headerDivider->setHeight(1.0f);
    headerDivider->setBackgroundColor(theme::kBorder);
    panel->addChild(headerDivider);

    m_feedback = makeBlockText(
            m_feedbackText,
            11.5f,
            m_feedbackError ? theme::kDanger : theme::kSuccess);
    m_feedback->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    m_feedback->setPadding(LFLayoutEdge::Vertical, 8.0f);
    m_feedback->setBackgroundColor(theme::kPanel);
    m_feedback->setVisible(!m_feedbackText.empty());
    m_feedback->setDisplay(m_feedbackText.empty()
                                   ? LFDisplay::None
                                   : LFDisplay::Flex);
    panel->addChild(m_feedback);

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
    content->setPadding(LFLayoutEdge::Horizontal, 16.0f);
    content->setPadding(LFLayoutEdge::Top, 16.0f);
    content->setPadding(LFLayoutEdge::Bottom, 28.0f);
    content->setSpacing(14.0f);
    scroll->addChild(content);

    auto makeCard = [](const std::string& heading) {
        auto card = LFLinear::createVertical();
        card->matchParentWidth();
        card->wrapContentHeight();
        card->setPadding(LFLayoutEdge::All, 16.0f);
        card->setSpacing(10.0f);
        card->setBackgroundColor(theme::kPanel);
        card->setBorder(1.0f, theme::kBorder);
        card->setBorderRadius(12.0f);
        card->addChild(makeText(
                heading,
                15.0f,
                theme::kText,
                LFFontWeight::SemiBold));
        return card;
    };

    auto modelCard = makeCard("模型配置");
    if (m_loading && m_store->modelConfigs().empty()) {
        modelCard->addChild(makeBlockText(
                "正在读取模型配置…",
                13.0f,
                theme::kTextDim));
    } else if (m_store->modelConfigs().empty()) {
        modelCard->addChild(makeBlockText(
                "还没有模型配置，点击右上角创建。",
                13.0f,
                theme::kTextDim));
    } else {
        for (size_t index = 0;
             index < m_store->modelConfigs().size();
             ++index) {
            const ModelConfigSummary& config =
                    m_store->modelConfigs()[index];
            auto row = LFLinear::createHorizontal();
            row->matchParentWidth();
            row->setHeight(50.0f);
            row->setPadding(LFLayoutEdge::Horizontal, 12.0f);
            row->setGravity(LFAlignment::Start, LFAlignment::Center);
            row->setSpacing(8.0f);
            row->setBackgroundColor(theme::kHover);
            row->setBorderRadius(10.0f);
            row->setOnTap(
                    [weak = weak_from_this(), id = config.id](
                            const LFPoint&) {
                        auto self = weak.lock();
                        if (self) {
                            pushMobileModelEditor(
                                    self->m_navigator.lock(),
                                    self->m_store,
                                    id,
                                    false);
                        }
                    });

            auto copy = LFLinear::createHorizontal();
            copy->setFlexGrow(1.0f);
            copy->setFlexShrink(1.0f);
            copy->wrapContentHeight();
            copy->setGravity(LFAlignment::Start, LFAlignment::Center);
            copy->setSpacing(7.0f);
            auto name = makeText(
                    config.name.empty() ? config.model : config.name,
                    14.0f,
                    theme::kText,
                    LFFontWeight::SemiBold);
            name->setFlexShrink(1.0f);
            name->setMaxLines(1);
            copy->addChild(name);
            if (index == 0) {
                auto badge = makeText(
                        "默认",
                        10.5f,
                        theme::kTextDim,
                        LFFontWeight::Medium);
                badge->setBackgroundColor(theme::kPanel);
                badge->setBorderRadius(9.0f);
                badge->setPadding(LFLayoutEdge::Horizontal, 7.0f);
                badge->setPadding(LFLayoutEdge::Vertical, 3.0f);
                copy->addChild(badge);
            }
            row->addChild(copy);
            row->addChild(makeText(
                    "编辑",
                    12.0f,
                    theme::kText,
                    LFFontWeight::Medium));
            row->addChild(makeIcon("icon_chevron_right.png", 17.0f));
            modelCard->addChild(row);
        }
    }
    content->addChild(modelCard);

    auto imageCard = makeCard("图片输入平台");
    std::vector<std::pair<std::string, std::string>> platformOptions;
    std::vector<std::string> platformIDs;
    for (const ImagePlatformInfo& platform : m_store->imagePlatforms()) {
        platformOptions.emplace_back(platform.platform, platform.displayName);
        platformIDs.push_back(platform.platform);
    }
    if (platformOptions.empty()) {
        platformOptions.emplace_back("base64", "Base64");
        platformIDs.push_back("base64");
    }
    std::string selectedPlatform = m_store->imagePlatformPreference();
    if (std::find(platformIDs.begin(), platformIDs.end(), selectedPlatform) ==
        platformIDs.end()) {
        selectedPlatform = platformIDs.front();
    }
    imageCard->addChild(makeChoiceRow(
            platformOptions,
            selectedPlatform,
            [store = m_store](const std::string& value) {
                store->setImagePlatformPreference(value);
            }));
    imageCard->addChild(makeBlockText(
            "该选择只保存在当前客户端，不存在的平台会由服务端回退。",
            11.5f,
            theme::kTextFaint));
    content->addChild(imageCard);

    auto serverCard = makeCard("服务器连接状态");
    auto serverRow = LFLinear::createHorizontal();
    serverRow->matchParentWidth();
    serverRow->wrapContentHeight();
    serverRow->setGravity(LFAlignment::Start, LFAlignment::Center);
    serverRow->setSpacing(8.0f);
    auto address = makeText(
            m_store->baseUrl(),
            12.0f,
            theme::kTextDim,
            LFFontWeight::Medium);
    address->setFlexGrow(1.0f);
    address->setFlexShrink(1.0f);
    address->setMaxLines(1);
    serverRow->addChild(address);
    const bool connected =
            m_store->connected() || m_store->serverConnected();
    const uint32_t connectionColor = connected
            ? theme::kSuccess
            : theme::kDanger;
    auto dot = LFBox::create();
    dot->setWidth(7.0f);
    dot->setHeight(7.0f);
    dot->setBorderRadius(4.0f);
    dot->setBackgroundColor(connectionColor);
    serverRow->addChild(dot);
    serverRow->addChild(makeText(
            connected ? "已连接" : "未连接",
            11.5f,
            connectionColor,
            LFFontWeight::Medium));
    serverCard->addChild(serverRow);
    content->addChild(serverCard);

    mountPageRoot(panel);
    scroll->scrollTo(0.0f, false);
}

void AgentSettingsPanel::rebuild() {
    if (!isActive()) return;
    if (m_mobile && m_mobilePage == MobilePage::Overview) {
        rebuildMobileOverview();
        return;
    }
    auto panel = makeDialogPanel(m_mobile, 780.0f);
    m_feedback = makeText(
            m_feedbackText,
            11.5f,
            m_feedbackError ? theme::kDanger : theme::kSuccess);
    m_saveButton = makeSettingsButton(
            m_saving ? "保存中…" : "保存配置",
            m_mobile ? 38.0f : 32.0f,
            m_mobile ? theme::kAccentSoft : theme::kText,
            m_mobile ? theme::kText : 0xFFFFFFFF);
    m_saveButton->setBorder(0.0f, m_mobile ? theme::kBorder : 0x00000000);
    if (m_mobile) m_saveButton->setBorderRadius(10.0f);
    m_saveButton->setEnabled(!m_loading && !m_saving);
    m_saveButton->setOnClick(
            [weak = weak_from_this()](LFButton*) {
                if (auto self = weak.lock()) self->save();
            });
    if (m_mobile) {
        auto backToOverview = makeSettingsButton(
                "返回列表",
                32.0f,
                theme::kHover,
                theme::kText);
        backToOverview->setBorder(0.0f, theme::kBorder);
        backToOverview->setOnClick(
                [weak = weak_from_this()](LFButton*) {
                    auto self = weak.lock();
                    if (self) self->dismissOrPop();
                });
        addDialogHeader(
                panel,
                m_selectedID.empty() ? "新建模型配置" : "编辑模型配置",
                {},
                m_overlay,
                {backToOverview},
                true,
                [weak = weak_from_this()]() {
                    auto self = weak.lock();
                    if (self) self->dismissOrPop();
                });
    } else {
        addDialogHeader(
                panel,
                "模型与联网设置",
                "配置保存在本机并即时作用于新会话",
                m_overlay,
                {m_saveButton});
    }
    addFeedbackBar(panel, m_feedback);

    std::shared_ptr<LFLinear> content;
    auto scroll = addDialogBody(panel, content);
    m_testFeedback.reset();

    if (m_loading) {
        auto loading = makeBlockText(
                "正在读取配置…",
                13.0f,
                theme::kTextDim);
        loading->setTextHAlign(LFTextHAlign::Center);
        loading->setMargin(LFLayoutEdge::Top, 56.0f);
        content->addChild(loading);
    } else {
        auto modelSection = m_mobile
                ? addSection(content, "模型信息")
                : addSection(
                          content,
                          "模型配置",
                          "新会话默认使用列表第一项");

        if (!m_mobile) {
        auto actions = LFLinear::createHorizontal();
        actions->matchParentWidth();
        actions->wrapContentHeight();
        actions->setGravity(LFAlignment::End, LFAlignment::Center);
        actions->setSpacing(8.0f);
        auto create = makeSettingsButton("新建模型配置", 34.0f);
        create->setOnClick(
                [weak = weak_from_this()](LFButton*) {
                    if (auto self = weak.lock()) self->beginCreate();
                });
        actions->addChild(create);
        modelSection->addChild(actions);

        auto configGrid = makeGrid(m_mobile);
        for (size_t index = 0;
             index < m_store->modelConfigs().size();
             ++index) {
            const ModelConfigSummary& config =
                    m_store->modelConfigs()[index];
            const bool selected = config.id == m_selectedID;
            auto card = LFLinear::createVertical();
            card->matchParentWidth();
            card->wrapContentHeight();
            card->setPadding(LFLayoutEdge::All, 11.0f);
            card->setSpacing(3.0f);
            card->setBackgroundColor(
                    selected ? theme::kHover : theme::kPanel);
            card->setBorder(
                    1.0f,
                    selected ? theme::kTextFaint : theme::kBorder);
            card->setBorderRadius(9.0f);
            card->setOnTap(
                    [weak = weak_from_this(),
                     id = config.id](const LFPoint&) {
                        if (auto self = weak.lock()) {
                            self->selectModelConfig(id);
                        }
                    });
            card->setOnHoverChange(
                    [weakCard = std::weak_ptr<LFLinear>(card),
                     selected](bool hovered) {
                        if (auto target = weakCard.lock()) {
                            target->setBackgroundColor(
                                    hovered || selected
                                            ? theme::kHover
                                            : theme::kPanel);
                        }
                    });
            card->addChild(makeBlockText(
                    config.name.empty() ? config.model : config.name,
                    12.5f,
                    theme::kText,
                    LFFontWeight::Medium));
            auto detail = config.model;
            if (index == 0) detail += " · 新会话默认";
            if (selected) detail += " · 当前编辑";
            card->addChild(makeBlockText(
                    detail,
                    10.5f,
                    theme::kTextFaint));
            configGrid->addChild(card);
        }
        modelSection->addChild(configGrid);
        if (m_store->modelConfigs().empty()) {
            modelSection->addChild(makeBlockText(
                    "还没有模型配置，请先创建一项。",
                    11.5f,
                    theme::kTextFaint));
        }
        if (m_selectedID.empty()) {
            modelSection->addChild(makeBlockText(
                    "正在新建模型配置",
                    11.5f,
                    theme::kTextDim,
                    LFFontWeight::Medium));
        }
        }

        auto modelGrid = makeGrid(m_mobile);
        auto nameInput = makeInput(m_form.name, "例如：长上下文模型");
        nameInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) self->m_form.name = value;
                });
        modelGrid->addChild(makeField("配置名称", nameInput));

        auto modelInput = makeInput(m_form.model, "例如 gpt-5");
        modelInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) self->m_form.model = value;
                });
        modelGrid->addChild(makeField("模型 ID", modelInput));

        auto baseInput = makeInput(
                m_form.baseUrl,
                "https://api.openai.com/v1");
        baseInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.baseUrl = value;
                    }
                });
        modelGrid->addChild(makeField("接口地址", baseInput));

        auto apiKeyInput = makeInput(
                m_form.apiKey,
                m_form.clearApiKey
                        ? "保存后将清除当前值"
                        : m_hasApiKey
                        ? "已保存，输入新密钥可替换"
                        : "请输入 API Key",
                true);
        apiKeyInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.apiKey = value;
                    }
                });
        auto apiKeyField = LFLinear::createVertical();
        apiKeyField->matchParentWidth();
        apiKeyField->wrapContentHeight();
        apiKeyField->setSpacing(6.0f);
        auto apiLabel = LFLinear::createHorizontal();
        apiLabel->matchParentWidth();
        apiLabel->wrapContentHeight();
        apiLabel->setGravity(LFAlignment::Start, LFAlignment::Center);
        apiLabel->setSpacing(8.0f);
        auto apiText = makeText(
                "API Key",
                12.0f,
                theme::kText,
                LFFontWeight::Medium);
        apiText->setFlexGrow(1.0f);
        apiLabel->addChild(apiText);
        apiLabel->addChild(makeText(
                m_form.clearApiKey
                        ? "保存后清除"
                        : m_hasApiKey ? "已保存" : "未配置",
                10.5f,
                m_hasApiKey && !m_form.clearApiKey
                        ? theme::kSuccess
                        : theme::kTextFaint));
        if (m_hasApiKey) {
            auto clear = makeSettingsButton(
                    m_form.clearApiKey ? "取消" : "清除",
                    26.0f,
                    0x00000000,
                    theme::kTextDim);
            clear->setBorder(0.0f, 0x00000000);
            clear->setPadding(LFLayoutEdge::Horizontal, 6.0f);
            clear->setOnClick(
                    [weak = weak_from_this()](LFButton*) {
                        if (auto self = weak.lock()) {
                            self->m_form.clearApiKey =
                                    !self->m_form.clearApiKey;
                            self->m_form.apiKey.clear();
                            self->rebuild();
                        }
                    });
            apiLabel->addChild(clear);
        }
        apiKeyField->addChild(apiLabel);
        apiKeyField->addChild(apiKeyInput);
        apiKeyField->addChild(makeBlockText(
                "留空不会替换已保存的密钥",
                10.5f,
                theme::kTextFaint));
        modelGrid->addChild(apiKeyField);

        auto contextInput = makeInput(m_form.contextWindow, "128000");
        contextInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.contextWindow = value;
                    }
                });
        modelGrid->addChild(makeField("上下文窗口", contextInput));

        auto outputInput = makeInput(m_form.maxOutputTokens, "8192");
        outputInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.maxOutputTokens = value;
                    }
                });
        modelGrid->addChild(makeField("单轮输出上限", outputInput));

        auto temperatureInput = makeInput(
                m_form.temperature,
                "使用模型默认值");
        temperatureInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.temperature = value;
                    }
                });
        modelGrid->addChild(makeField("温度", temperatureInput));
        modelSection->addChild(modelGrid);

        auto headersInput = makeTextArea(
                m_form.extraHeaders,
                "X-Project: example\nX-Region: cn",
                74.0f);
        headersInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.extraHeaders = value;
                    }
                });
        auto headersField =
                makeField(
                        "附加请求头",
                        headersInput,
                        m_hasExtraHeaders
                                ? "已保存请求头；留空保持，点击清除后保存才会移除"
                                : "多个请求头用分号或换行分隔");
        if (m_hasExtraHeaders) {
            auto clearHeaders = makeSettingsButton(
                    m_form.clearExtraHeaders
                            ? "取消清除请求头"
                            : "清除已保存请求头",
                    30.0f,
                    0x00000000,
                    m_form.clearExtraHeaders
                            ? theme::kTextDim
                            : theme::kDanger);
            clearHeaders->setAlignSelf(LFAlign::FlexEnd);
            clearHeaders->setBorder(0.0f, 0x00000000);
            clearHeaders->setOnClick(
                    [weak = weak_from_this()](LFButton*) {
                        if (auto self = weak.lock()) {
                            self->m_form.clearExtraHeaders =
                                    !self->m_form.clearExtraHeaders;
                            self->m_form.extraHeaders.clear();
                            self->rebuild();
                        }
                    });
            headersField->addChild(clearHeaders);
        }
        modelSection->addChild(headersField);

        auto efforts = LFLinear::createVertical();
        efforts->matchParentWidth();
        efforts->wrapContentHeight();
        efforts->setSpacing(7.0f);
        efforts->addChild(makeBlockText(
                "支持的思考强度",
                12.0f,
                theme::kText,
                LFFontWeight::Medium));
        auto effortRow = LFLinear::createHorizontal();
        effortRow->matchParentWidth();
        effortRow->wrapContentHeight();
        effortRow->setSpacing(8.0f);
        effortRow->setRowSpacing(8.0f);
        effortRow->setFlexWrap(LFWrap::Wrap);
        for (const std::string& effort :
             m_store->availableReasoningEfforts()) {
            const bool checked = std::find(
                    m_form.supportedReasoningEfforts.begin(),
                    m_form.supportedReasoningEfforts.end(),
                    effort) !=
                    m_form.supportedReasoningEfforts.end();
            auto checkbox = LFCheckbox::create(effort, checked);
            checkbox->setBoxSize(18.0f);
            checkbox->setFontSize(12.0f);
            checkbox->setLabelSpacing(7.0f);
            checkbox->setTextColor(theme::kTextDim, theme::kText);
            checkbox->setIndicatorColor(theme::kBackground, theme::kText);
            checkbox->setBorderColor(theme::kBorderStrong, theme::kText);
            checkbox->setCheckmarkColor(0xFFFFFFFF);
            checkbox->setOnCheckedChanged(
                    [weak = weak_from_this(), effort](bool value) {
                        auto self = weak.lock();
                        if (!self) return;
                        auto& values =
                                self->m_form.supportedReasoningEfforts;
                        auto iterator = std::find(
                                values.begin(),
                                values.end(),
                                effort);
                        if (value && iterator == values.end()) {
                            values.push_back(effort);
                        } else if (!value && iterator != values.end()) {
                            values.erase(iterator);
                        }
                    });
            effortRow->addChild(checkbox);
        }
        efforts->addChild(effortRow);
        efforts->addChild(makeBlockText(
                "全不选时不发送 reasoning_effort",
                10.5f,
                theme::kTextFaint));
        modelSection->addChild(efforts);

        auto testActions = LFLinear::createHorizontal();
        testActions->matchParentWidth();
        testActions->wrapContentHeight();
        testActions->setGravity(LFAlignment::Start, LFAlignment::Center);
        testActions->setSpacing(8.0f);
        m_testFeedback = makeText(
                "",
                11.0f,
                theme::kTextFaint);
        m_testFeedback->setFlexGrow(1.0f);
        m_testFeedback->setFlexShrink(1.0f);
        testActions->addChild(m_testFeedback);
        if (!m_selectedID.empty()) {
            auto remove = makeSettingsButton(
                    "删除模型配置",
                    34.0f,
                    theme::kBackground,
                    theme::kDanger);
            remove->setBorder(1.0f, kDangerBorder);
            auto armed = std::make_shared<bool>(false);
            remove->setOnClick(
                    [weak = weak_from_this(),
                     weakButton = std::weak_ptr<LFButton>(remove),
                     armed](LFButton*) {
                        auto self = weak.lock();
                        auto button = weakButton.lock();
                        if (!self || !button || self->m_deleting) return;
                        if (!*armed) {
                            *armed = true;
                            button->setText("确认删除");
                            button->setBackgroundColor(
                                    LFButtonState::Normal,
                                    theme::kDanger);
                            button->setTextColor(0xFFFFFFFF);
                            button->setBorder(0.0f, 0x00000000);
                            self->updateFeedback(
                                    "再次点击将删除该模型配置",
                                    true);
                            return;
                        }
                        self->m_deleting = true;
                        button->setEnabled(false);
                        self->updateFeedback(
                                "正在删除模型配置…",
                                false);
                        std::weak_ptr<AgentSettingsPanel> weakSelf = weak;
                        self->m_store->deleteModelConfig(
                                self->m_selectedID,
                                [weakSelf](bool ok) {
                                    auto panel = weakSelf.lock();
                                    if (!panel) return;
                                    panel->m_deleting = false;
                                    if (!ok) {
                                        panel->updateFeedback(
                                                "模型配置删除失败",
                                                true);
                                        return;
                                    }
                                    panel->m_selectedID.clear();
                                    panel->m_feedbackText =
                                            "模型配置已删除";
                                    panel->m_feedbackError = false;
                                    panel->reload();
                                });
                    });
            testActions->addChild(remove);
        }
        auto test = makeSettingsButton("测试连接", 34.0f);
        test->setEnabled(!m_testing);
        test->setOnClick(
                [weak = weak_from_this()](LFButton*) {
                    if (auto self = weak.lock()) self->testConnection();
                });
        testActions->addChild(test);
        modelSection->addChild(testActions);

        addDivider(content);
        auto webSection = addSection(
                content,
                "联网能力",
                "搜索和网页读取可分别配置");
        auto webGrid = makeGrid(m_mobile);
        const std::vector<std::pair<std::string, std::string>>
                providerOptions = {
                        {"", "不启用"},
                        {"deepseek", "DeepSeek"},
                        {"glm", "GLM"},
                        {"tavily", "Tavily"},
                };
        auto searchProvider = makeChoiceRow(
                providerOptions,
                m_form.webSearchProvider,
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.webSearchProvider = value;
                    }
                });
        webGrid->addChild(makeField("搜索服务", searchProvider));

        auto searchKeyInput = makeInput(
                m_form.webSearchApiKey,
                m_form.clearWebSearchApiKey
                        ? "保存后将清除当前值"
                        : m_hasWebSearchApiKey
                        ? "已保存，输入新密钥可替换"
                        : "请输入搜索 API Key",
                true);
        searchKeyInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.webSearchApiKey = value;
                    }
                });
        auto searchKeyField = makeField(
                "搜索 API Key",
                searchKeyInput,
                m_hasWebSearchApiKey
                        ? "已保存；留空保持当前密钥"
                        : "未配置");
        if (m_hasWebSearchApiKey) {
            auto clearSearch = makeSettingsButton(
                    m_form.clearWebSearchApiKey ? "取消清除" : "清除",
                    28.0f,
                    0x00000000,
                    theme::kTextDim);
            clearSearch->setAlignSelf(LFAlign::FlexEnd);
            clearSearch->setBorder(0.0f, 0x00000000);
            clearSearch->setOnClick(
                    [weak = weak_from_this()](LFButton*) {
                        if (auto self = weak.lock()) {
                            self->m_form.clearWebSearchApiKey =
                                    !self->m_form.clearWebSearchApiKey;
                            self->m_form.webSearchApiKey.clear();
                            self->rebuild();
                        }
                    });
            searchKeyField->addChild(clearSearch);
        }
        webGrid->addChild(searchKeyField);

        auto fetchProvider = makeChoiceRow(
                providerOptions,
                m_form.webFetchProvider,
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.webFetchProvider = value;
                    }
                });
        webGrid->addChild(makeField("网页读取服务", fetchProvider));

        auto fetchKeyInput = makeInput(
                m_form.webFetchApiKey,
                m_form.clearWebFetchApiKey
                        ? "保存后将清除当前值"
                        : m_hasWebFetchApiKey
                        ? "已保存，输入新密钥可替换"
                        : "请输入网页读取 API Key",
                true);
        fetchKeyInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.webFetchApiKey = value;
                    }
                });
        auto fetchKeyField = makeField(
                "网页读取 API Key",
                fetchKeyInput,
                m_hasWebFetchApiKey
                        ? "已保存；留空保持当前密钥"
                        : "未配置");
        if (m_hasWebFetchApiKey) {
            auto clearFetch = makeSettingsButton(
                    m_form.clearWebFetchApiKey ? "取消清除" : "清除",
                    28.0f,
                    0x00000000,
                    theme::kTextDim);
            clearFetch->setAlignSelf(LFAlign::FlexEnd);
            clearFetch->setBorder(0.0f, 0x00000000);
            clearFetch->setOnClick(
                    [weak = weak_from_this()](LFButton*) {
                        if (auto self = weak.lock()) {
                            self->m_form.clearWebFetchApiKey =
                                    !self->m_form.clearWebFetchApiKey;
                            self->m_form.webFetchApiKey.clear();
                            self->rebuild();
                        }
                    });
            fetchKeyField->addChild(clearFetch);
        }
        webGrid->addChild(fetchKeyField);

        auto timeoutInput = makeInput(
                m_form.webTimeoutMs,
                "30000");
        timeoutInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.webTimeoutMs = value;
                    }
                });
        webGrid->addChild(makeField(
                "联网超时",
                timeoutInput,
                "单位毫秒，最大 120000"));

        auto bytesInput = makeInput(
                m_form.webMaxResponseBytes,
                "8388608");
        bytesInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.webMaxResponseBytes = value;
                    }
                });
        webGrid->addChild(makeField(
                "联网响应上限",
                bytesInput,
                "单位字节，最大 32 MB"));
        webSection->addChild(webGrid);
        webSection->addChild(makeBlockText(
                "服务与对应密钥都配置后，Agent 才会获得相应工具。",
                10.5f,
                theme::kTextFaint));

        if (!m_mobile) {
            addDivider(content);
            auto imageSection = addSection(
                    content,
                    "图片输入",
                    "平台列表由 Koda Server 提供");
            std::vector<std::pair<std::string, std::string>>
                    platformOptions;
            std::vector<std::string> platformIDs;
            for (const ImagePlatformInfo& platform :
                 m_store->imagePlatforms()) {
                platformOptions.emplace_back(
                        platform.platform,
                        platform.displayName);
                platformIDs.push_back(platform.platform);
            }
            if (platformOptions.empty()) {
                platformOptions.emplace_back("base64", "Base64");
                platformIDs.push_back("base64");
            }
            std::string selectedPlatform =
                    m_store->imagePlatformPreference();
            if (std::find(
                        platformIDs.begin(),
                        platformIDs.end(),
                        selectedPlatform) == platformIDs.end()) {
                selectedPlatform = platformIDs.front();
            }
            auto platformChoices = makeChoiceRow(
                    platformOptions,
                    selectedPlatform,
                    [weak = weak_from_this()](const std::string& value) {
                        auto self = weak.lock();
                        if (!self) return;
                        self->m_store->setImagePlatformPreference(value);
                    });
            imageSection->addChild(makeField(
                    "图片发送方式",
                    platformChoices,
                    "该选择只保存在当前客户端；不存在的平台会由服务端回退。"));

            addDivider(content);
            auto serverSection = addSection(
                    content,
                    "Koda Server 与工作区",
                    "本机服务");
            serverSection->addChild(makeBlockText(
                    "当前服务：" + m_store->baseUrl(),
                    11.5f,
                    theme::kTextDim));
            auto row = LFLinear::createHorizontal();
            row->matchParentWidth();
            row->wrapContentHeight();
            row->setGravity(LFAlignment::Start, LFAlignment::Center);
            row->setSpacing(8.0f);
            serverSection->addChild(row);
            auto workspaceInput =
                    makeInput("", "/Users/you/project");
            workspaceInput->setFlexGrow(1.0f);
            workspaceInput->setFlexShrink(1.0f);
            row->addChild(workspaceInput);
            auto add = makeSettingsButton("添加", 40.0f);
            add->setWidth(72.0f);
            row->addChild(add);
            auto status = makeBlockText("", 10.5f, theme::kTextFaint);
            serverSection->addChild(status);
            auto submit = [weak = weak_from_this(),
                           weakInput = std::weak_ptr<LFInput>(workspaceInput),
                           weakStatus = std::weak_ptr<LFText>(status)]() {
                auto self = weak.lock();
                auto input = weakInput.lock();
                if (!self || !input) return;
                self->addWorkspace(input->getText(), weakStatus.lock());
            };
            add->setOnClick(
                    [submit](LFButton*) { submit(); });
            workspaceInput->setOnSubmit(
                    [submit](const std::string&) { submit(); });
        }
    }

    if (m_mobile && !m_loading) {
        auto actions = LFLinear::createHorizontal();
        actions->matchParentWidth();
        actions->wrapContentHeight();
        actions->setGravity(LFAlignment::End, LFAlignment::Center);
        actions->setPadding(LFLayoutEdge::Top, 12.0f);
        actions->addChild(m_saveButton);
        content->addChild(actions);
    }

    panel->setOnKeyDown(
            [weakOverlay = std::weak_ptr<LFOverlay>(m_overlay)](
                    LFKeyEvent& event) {
                if (event.keyCode != LFKeyCode::Escape) return;
                if (auto overlay = weakOverlay.lock()) overlay->dismiss();
                event.stopPropagation();
            });
    if (m_pageMode) {
        mountPageRoot(panel);
    } else {
        m_overlay->show(panel, LFBoxAlign::Center);
    }
    if (!m_mobile) {
        std::weak_ptr<LFLinear> weakPanel = panel;
        LFEngine::getInstance().addFrameTask([weakPanel]() {
            if (auto target = weakPanel.lock()) target->requestFocus();
            return false;
        });
    }
    scroll->scrollTo(0.0f, false);
}

} // namespace koda_client
