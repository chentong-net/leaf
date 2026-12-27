#include "AgentSettingsPanel.h"

#include "AgentTheme.h"
#include "KodaUi.h"
#include "LFCheckbox.h"
#include "LFEngine.h"
#include "view/base/LFInput.h"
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

namespace {

constexpr float kPanelRadius = 16.0f;
constexpr uint32_t kModalBarrier = 0x7309090B;
constexpr uint32_t kDangerBorder = 0xFFF0CFCF;

using namespace ui;

std::shared_ptr<LFButton> makeSettingsButton(
        const std::string& label,
        float height = 36.0f,
        uint32_t background = theme::kPanel,
        uint32_t textColor = theme::kText) {
    return ui::makeButton(
            label,
            height,
            background,
            textColor,
            13.0f,
            13.0f);
}

std::shared_ptr<LFLinear> makeChoiceRow(
        const std::vector<std::pair<std::string, std::string>>& options,
        const std::string& selectedValue,
        const std::function<void(const std::string&)>& onSelected) {
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->wrapContentHeight();
    row->setSpacing(7.0f);
    row->setRowSpacing(7.0f);
    row->setFlexWrap(LFWrap::Wrap);
    auto selected =
            std::make_shared<std::string>(selectedValue);
    auto buttons =
            std::make_shared<std::vector<std::shared_ptr<LFButton>>>();
    auto applySelection = [buttons, options, selected](
                                  const std::string& value) {
        *selected = value;
        for (size_t index = 0; index < buttons->size(); ++index) {
            const bool active =
                    options[index].first == *selected;
            auto button = (*buttons)[index];
            button->setBackgroundColor(
                    LFButtonState::Normal,
                    active ? theme::kText : theme::kPanel);
            button->setBackgroundColor(
                    LFButtonState::Pressed,
                    active ? theme::kText : theme::kHover);
            button->setTextColor(
                    active ? 0xFFFFFFFF : theme::kTextDim);
        }
    };
    for (const auto& option : options) {
        const std::string value = option.first;
        const std::string label = option.second;
        auto button = makeSettingsButton(
                label,
                34.0f,
                value == selectedValue ? theme::kText : theme::kPanel,
                value == selectedValue ? 0xFFFFFFFF : theme::kTextDim);
        button->setClickEffect(LFClickEffect::None);
        button->setOnClick(
                [value, onSelected, applySelection](LFButton*) {
                    if (onSelected) onSelected(value);
                    applySelection(value);
                });
        buttons->push_back(button);
        row->addChild(button);
    }
    return row;
}

void styleInput(const std::shared_ptr<LFInput>& input) {
    input->setHeight(40.0f);
    input->matchParentWidth();
    input->setFontSize(13.0f);
    input->setBackgroundColor(theme::kHover);
    input->setBorder(1.0f, theme::kBorder);
    input->setBorderRadius(10.0f);
    input->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    input->setTextColor(theme::kText);
    input->setPlaceholderColor(theme::kTextFaint);
    input->setCursorColor(theme::kText);
    input->setOnFocusChange(
            [weak = std::weak_ptr<LFInput>(input)](bool focused) {
                if (auto target = weak.lock()) {
                    target->setBorder(
                            1.0f,
                            focused
                                    ? theme::kBorderStrong
                                    : theme::kBorder);
                    target->setBackgroundColor(
                            focused ? theme::kPanel : theme::kHover);
                }
            });
}

std::shared_ptr<LFInput> makeInput(
        const std::string& value,
        const std::string& placeholder,
        bool password = false) {
    auto input = LFInput::create();
    styleInput(input);
    input->setText(value);
    input->setPlaceholder(placeholder);
    input->setPasswordMode(password);
    return input;
}

void styleTextArea(const std::shared_ptr<LFTextArea>& input) {
    input->setHeight(88.0f);
    input->matchParentWidth();
    input->setFontSize(12.5f);
    input->setLineHeight(1.55f);
    input->setBackgroundColor(theme::kHover);
    input->setBorder(1.0f, theme::kBorder);
    input->setBorderRadius(10.0f);
    input->setPadding(LFLayoutEdge::Horizontal, 12.0f);
    input->setPadding(LFLayoutEdge::Vertical, 10.0f);
    input->setTextColor(theme::kText);
    input->setPlaceholderColor(theme::kTextFaint);
    input->setCursorColor(theme::kText);
}

std::shared_ptr<LFTextArea> makeTextArea(
        const std::string& value,
        const std::string& placeholder,
        float height = 88.0f) {
    auto input = LFTextArea::create();
    styleTextArea(input);
    input->setHeight(height);
    input->setText(value);
    input->setPlaceholder(placeholder);
    return input;
}

std::shared_ptr<LFLinear> makeField(
        const std::string& label,
        const LFNode::Ptr& control,
        const std::string& hint = {}) {
    auto field = LFLinear::createVertical();
    field->matchParentWidth();
    field->wrapContentHeight();
    field->setSpacing(6.0f);
    field->addChild(makeBlockText(
            label,
            12.0f,
            theme::kText,
            LFFontWeight::Medium));
    field->addChild(control);
    if (!hint.empty()) {
        field->addChild(makeBlockText(hint, 10.5f, theme::kTextFaint));
    }
    return field;
}

void addDivider(const std::shared_ptr<LFLinear>& parent) {
    auto divider = LFBox::create();
    divider->matchParentWidth();
    divider->setHeight(1.0f);
    divider->setBackgroundColor(theme::kBorder);
    parent->addChild(divider);
}

std::shared_ptr<LFLinear> addSection(
        const std::shared_ptr<LFLinear>& parent,
        const std::string& title,
        const std::string& subtitle = {}) {
    auto heading = LFLinear::createHorizontal();
    heading->matchParentWidth();
    heading->wrapContentHeight();
    heading->setGravity(LFAlignment::Start, LFAlignment::Center);
    heading->setSpacing(10.0f);
    auto titleText = makeText(
            title,
            14.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    titleText->setFlexGrow(1.0f);
    heading->addChild(titleText);
    if (!subtitle.empty()) {
        heading->addChild(makeText(subtitle, 10.5f, theme::kTextFaint));
    }
    auto section = LFLinear::createVertical();
    section->matchParentWidth();
    section->wrapContentHeight();
    section->setSpacing(10.0f);
    section->setPadding(LFLayoutEdge::All, 16.0f);
    section->setBackgroundColor(theme::kPanel);
    section->setBorder(1.0f, theme::kBorder);
    section->setBorderRadius(12.0f);
    section->addChild(heading);
    parent->addChild(section);
    return section;
}

std::shared_ptr<LFGrid> makeGrid(bool mobile) {
    auto grid = LFGrid::create(mobile ? 1 : 2, 8.0f);
    grid->matchParentWidth();
    grid->wrapContentHeight();
    return grid;
}

std::pair<float, float> dialogSize(bool mobile, float desktopWidth) {
    const float windowWidth =
            LFEngine::getInstance().getWindowWidth();
    const float windowHeight =
            LFEngine::getInstance().getWindowHeight();
    if (mobile) return {windowWidth, windowHeight};
    constexpr float horizontalMargin = 24.0f;
    constexpr float verticalMargin = 24.0f;
    const float width = std::max(
            260.0f,
            std::min(
                    desktopWidth,
                    windowWidth - horizontalMargin * 2.0f));
    const float height = std::max(
            360.0f,
            std::min(760.0f, windowHeight - verticalMargin * 2.0f));
    return {width, height};
}

std::shared_ptr<LFLinear> makeDialogPanel(
        bool mobile,
        float desktopWidth) {
    const auto [width, height] = dialogSize(mobile, desktopWidth);
    auto panel = LFLinear::createVertical();
    panel->setFocusable(true);
    panel->setWidth(width);
    panel->setHeight(height);
    panel->setFlexShrink(0.0f);
    panel->setBackgroundColor(theme::kBackground);
    panel->setBorder(mobile ? 0.0f : 1.0f, theme::kBorderStrong);
    panel->setBorderRadius(mobile ? 0.0f : kPanelRadius);
    if (!mobile) {
        panel->setShadow(0.0f, 12.0f, 42.0f, 0.0f, 0x26000000);
    }
    panel->setMasksToBounds(true);
    return panel;
}

std::shared_ptr<LFLinear> addDialogHeader(
        const std::shared_ptr<LFLinear>& panel,
        const std::string& title,
        const std::string& subtitle,
        const std::shared_ptr<LFOverlay>& overlay,
        const std::vector<LFNode::Ptr>& actions = {},
        bool mobile = false,
        std::function<void()> onBack = nullptr) {
    if (mobile) {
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
        back->setOnClick(
                [weakOverlay = std::weak_ptr<LFOverlay>(overlay),
                 onBack = std::move(onBack)](LFButton*) {
                    if (onBack) {
                        onBack();
                    } else if (auto target = weakOverlay.lock()) {
                        target->dismiss();
                    }
                });
        header->addChild(back);

        auto heading = makeText(
                title,
                18.0f,
                theme::kText,
                LFFontWeight::SemiBold);
        heading->setFlexGrow(1.0f);
        heading->setFlexShrink(1.0f);
        heading->setMaxLines(1);
        header->addChild(heading);
        for (const LFNode::Ptr& action : actions) {
            if (action) header->addChild(action);
        }
        addDivider(panel);
        return header;
    }

    auto header = LFLinear::createHorizontal();
    header->matchParentWidth();
    header->wrapContentHeight();
    header->setGravity(LFAlignment::Start, LFAlignment::Center);
    header->setPadding(LFLayoutEdge::Horizontal, 20.0f);
    header->setPadding(LFLayoutEdge::Top, 18.0f);
    header->setPadding(LFLayoutEdge::Bottom, 14.0f);
    header->setSpacing(12.0f);
    panel->addChild(header);

    auto copy = LFLinear::createVertical();
    copy->setFlexGrow(1.0f);
    copy->setFlexShrink(1.0f);
    copy->wrapContentHeight();
    copy->setSpacing(3.0f);
    copy->addChild(makeBlockText(
            title,
            19.0f,
            theme::kText,
            LFFontWeight::SemiBold));
    if (!subtitle.empty()) {
        copy->addChild(makeBlockText(
                subtitle,
                11.5f,
                theme::kTextDim));
    }
    header->addChild(copy);

    for (const LFNode::Ptr& action : actions) {
        if (action) header->addChild(action);
    }

    auto close = makeSettingsButton(
            "关闭",
            32.0f,
            0x00000000,
            theme::kTextDim);
    close->setBorder(0.0f, 0x00000000);
    close->setOnClick([weakOverlay = std::weak_ptr<LFOverlay>(overlay)](
                              LFButton*) {
        if (auto target = weakOverlay.lock()) target->dismiss();
    });
    header->addChild(close);
    addDivider(panel);
    return header;
}

void addFeedbackBar(
        const std::shared_ptr<LFLinear>& panel,
        const std::shared_ptr<LFText>& feedback) {
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->wrapContentHeight();
    row->setPadding(LFLayoutEdge::Horizontal, 20.0f);
    row->setPadding(LFLayoutEdge::Vertical, 8.0f);
    feedback->matchParentWidth();
    feedback->setMaxLines(2);
    row->addChild(feedback);
    panel->addChild(row);
    addDivider(panel);
}

void addActionBar(
        const std::shared_ptr<LFLinear>& panel,
        const std::vector<LFNode::Ptr>& actions) {
    if (actions.empty()) return;
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->wrapContentHeight();
    row->setGravity(LFAlignment::End, LFAlignment::Center);
    row->setPadding(LFLayoutEdge::Horizontal, 20.0f);
    row->setPadding(LFLayoutEdge::Top, 8.0f);
    row->setSpacing(8.0f);
    for (const LFNode::Ptr& action : actions) {
        if (action) row->addChild(action);
    }
    panel->addChild(row);
}

std::shared_ptr<LFScrollView> addDialogBody(
        const std::shared_ptr<LFLinear>& panel,
        std::shared_ptr<LFLinear>& content) {
    auto scroll = LFScrollView::createVertical();
    scroll->matchParentWidth();
    scroll->setFlexGrow(1.0f);
    scroll->setFlexShrink(1.0f);
    scroll->setFlexBasis(0.0f);
    scroll->setMinHeight(0.0f);
    scroll->setBounces(true);
    // 弹窗面板负责绘制圆角背景，正文视口不能再用矩形背景覆盖底部圆角。
    panel->addChild(scroll);

    content = LFLinear::createVertical();
    content->matchParentWidth();
    content->wrapContentHeight();
    content->setPadding(LFLayoutEdge::All, 20.0f);
    content->setSpacing(16.0f);
    scroll->addChild(content);
    return scroll;
}

std::shared_ptr<LFLinear> makeReadonlyBlock(const std::string& value) {
    auto box = LFLinear::createVertical();
    box->matchParentWidth();
    box->wrapContentHeight();
    box->setPadding(LFLayoutEdge::All, 12.0f);
    box->setBackgroundColor(theme::kPanel);
    box->setBorder(1.0f, theme::kBorder);
    box->setBorderRadius(9.0f);
    box->addChild(makeBlockText(value, 12.5f, theme::kTextDim));
    return box;
}

} // namespace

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

void AgentSettingsPanel::show() {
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

void AgentSettingsPanel::reload() {
    std::weak_ptr<AgentSettingsPanel> weak = weak_from_this();
    m_store->refreshModelConfigs(
            [weak](bool ok, const std::string& message) mutable {
                auto self = weak.lock();
                if (!self || !self->m_overlay ||
                    !self->m_overlay->isShowing()) {
                    return;
                }
                self->m_loading = false;
                if (!ok) {
                    self->m_feedbackText = message;
                    self->m_feedbackError = true;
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
                if (!self || !self->m_overlay ||
                    !self->m_overlay->isShowing()) {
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
    if (!m_overlay) return;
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

    std::weak_ptr<LFOverlay> weakOverlay = m_overlay;
    auto back = makeIconButton(
            "icon_arrow_back.png",
            36.0f,
            19.0f,
            theme::kHover,
            theme::kBorder,
            theme::kBorder,
            9.0f);
    back->setOnClick([weakOverlay](LFButton*) {
        if (auto overlay = weakOverlay.lock()) overlay->dismiss();
    });
    header->addChild(back);

    auto title = makeText(
            "设置",
            18.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    title->setFlexGrow(1.0f);
    header->addChild(title);

    m_saveButton = makeSettingsButton(
            m_saving ? "保存中…" : "保存配置",
            36.0f,
            theme::kAccentSoft,
            theme::kText);
    m_saveButton->setBorder(0.0f, theme::kBorder);
    m_saveButton->setBorderRadius(10.0f);
    m_saveButton->setFontSize(12.5f);
    m_saveButton->setEnabled(!m_loading && !m_saving);
    m_saveButton->setOnClick([weak = weak_from_this()](LFButton*) {
        if (auto self = weak.lock()) self->save();
    });
    header->addChild(m_saveButton);

    auto headerDivider = LFBox::create();
    headerDivider->matchParentWidth();
    headerDivider->setHeight(1.0f);
    headerDivider->setBackgroundColor(theme::kBorder);
    panel->addChild(headerDivider);

    m_feedback = makeText(
            m_feedbackText,
            11.5f,
            m_feedbackError ? theme::kDanger : theme::kSuccess);
    m_feedback->matchParentWidth();
    m_feedback->wrapContentHeight();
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
    auto modelHeader = LFLinear::createHorizontal();
    modelHeader->matchParentWidth();
    modelHeader->wrapContentHeight();
    modelHeader->setGravity(LFAlignment::Start, LFAlignment::Center);
    auto modelTitle = modelHeader->getChildren();
    if (!modelTitle.empty()) {
        modelHeader->removeChild(modelTitle.front());
    }
    auto modelLabel = makeText(
            "模型配置",
            15.0f,
            theme::kText,
            LFFontWeight::SemiBold);
    modelLabel->setFlexGrow(1.0f);
    modelHeader->addChild(modelLabel);
    auto create = makeSettingsButton("新建模型配置", 32.0f, theme::kHover, theme::kText);
    create->setBorder(0.0f, theme::kBorder);
    create->setFontSize(11.5f);
    create->setOnClick([weak = weak_from_this()](LFButton*) {
        if (auto self = weak.lock()) self->beginCreate();
    });
    modelHeader->addChild(create);
    // Replace the plain heading with the action row.
    auto children = modelCard->getChildren();
    if (!children.empty()) modelCard->removeChild(children.front());
    modelCard->addChild(modelHeader);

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
            row->wrapContentHeight();
            row->setPadding(LFLayoutEdge::All, 12.0f);
            row->setSpacing(8.0f);
            row->setBackgroundColor(theme::kHover);
            row->setBorderRadius(10.0f);
            row->setOnTap(
                    [weak = weak_from_this(), id = config.id](
                            const LFPoint&) {
                        auto self = weak.lock();
                        if (!self) return;
                        self->m_mobilePage = MobilePage::ModelEdit;
                        self->selectModelConfig(id);
                    });
            auto copy = LFLinear::createVertical();
            copy->setFlexGrow(1.0f);
            copy->setFlexShrink(1.0f);
            copy->wrapContentHeight();
            copy->setSpacing(3.0f);
            auto nameRow = LFLinear::createHorizontal();
            nameRow->wrapContentWidth();
            nameRow->wrapContentHeight();
            nameRow->setGravity(LFAlignment::Start, LFAlignment::Center);
            nameRow->setSpacing(7.0f);
            nameRow->addChild(makeText(
                    config.name.empty() ? config.model : config.name,
                    14.0f,
                    theme::kText,
                    LFFontWeight::SemiBold));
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
                nameRow->addChild(badge);
            }
            copy->addChild(nameRow);
            copy->addChild(makeBlockText(
                    config.model,
                    11.5f,
                    theme::kTextDim));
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

    auto providerName = [](const std::string& provider) {
        if (provider.empty()) return std::string("不启用");
        if (provider == "deepseek") return std::string("DeepSeek");
        if (provider == "glm") return std::string("GLM");
        if (provider == "tavily") return std::string("Tavily");
        return provider;
    };
    auto webCard = makeCard("网页读取与联网");
    auto addValueRow = [&webCard](
                               const std::string& label,
                               const std::string& value) {
        auto row = LFLinear::createHorizontal();
        row->matchParentWidth();
        row->wrapContentHeight();
        row->setSpacing(8.0f);
        auto left = makeText(
                label,
                12.0f,
                theme::kTextDim,
                LFFontWeight::Medium);
        left->setFlexGrow(1.0f);
        row->addChild(left);
        row->addChild(makeText(
                value,
                12.0f,
                theme::kText,
                LFFontWeight::Medium));
        webCard->addChild(row);
    };
    addValueRow("网页搜索", providerName(m_form.webSearchProvider));
    addValueRow("网页读取", providerName(m_form.webFetchProvider));
    addValueRow("联网超时", m_form.webTimeoutMs + " ms");
    webCard->addChild(makeBlockText(
            "服务与对应密钥都配置后，Agent 才会获得相应工具。",
            11.5f,
            theme::kTextFaint));
    content->addChild(webCard);

    auto imageCard = makeCard("图片输入");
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
    const uint32_t connectionColor = m_store->connected()
            ? theme::kSuccess
            : theme::kDanger;
    auto dot = LFBox::create();
    dot->setWidth(7.0f);
    dot->setHeight(7.0f);
    dot->setBorderRadius(4.0f);
    dot->setBackgroundColor(connectionColor);
    serverRow->addChild(dot);
    serverRow->addChild(makeText(
            m_store->connected() ? "已连接" : "未连接",
            11.5f,
            connectionColor,
            LFFontWeight::Medium));
    serverCard->addChild(serverRow);
    content->addChild(serverCard);

    panel->setOnKeyDown(
            [weakOverlay](LFKeyEvent& event) {
                if (event.keyCode != LFKeyCode::Escape) return;
                if (auto overlay = weakOverlay.lock()) overlay->dismiss();
                event.stopPropagation();
            });
    m_overlay->show(panel, LFBoxAlign::Center);
    scroll->scrollTo(0.0f, false);
}

void AgentSettingsPanel::rebuild() {
    if (!m_overlay) return;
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
                    if (!self) return;
                    self->m_mobilePage = MobilePage::Overview;
                    self->m_feedbackText.clear();
                    self->m_feedbackError = false;
                    self->rebuild();
                });
        addDialogHeader(
                panel,
                m_selectedID.empty() ? "新建模型配置" : "编辑模型配置",
                {},
                m_overlay,
                {backToOverview},
                true);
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
        auto modelSection = addSection(
                content,
                "模型配置",
                "新会话默认使用列表第一项");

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
                m_mobile ? "移动端" : "本机服务");
        serverSection->addChild(makeBlockText(
                "当前服务：" + m_store->baseUrl(),
                11.5f,
                theme::kTextDim));
        if (m_mobile) {
            serverSection->addChild(makeBlockText(
                    "移动端工作区固定为应用内部项目目录，不支持手动添加。",
                    11.5f,
                    theme::kTextFaint));
        } else {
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

    if (m_mobile) {
        addActionBar(panel, {m_saveButton});
    }

    panel->setOnKeyDown(
            [weakOverlay = std::weak_ptr<LFOverlay>(m_overlay)](
                    LFKeyEvent& event) {
                if (event.keyCode != LFKeyCode::Escape) return;
                if (auto overlay = weakOverlay.lock()) overlay->dismiss();
                event.stopPropagation();
            });
    m_overlay->show(panel, LFBoxAlign::Center);
    if (!m_mobile) {
        std::weak_ptr<LFLinear> weakPanel = panel;
        LFEngine::getInstance().addFrameTask([weakPanel]() {
            if (auto target = weakPanel.lock()) target->requestFocus();
            return false;
        });
    }
    scroll->scrollTo(0.0f, false);
}

std::shared_ptr<AgentPromptProfilesPanel> AgentPromptProfilesPanel::create(
        std::shared_ptr<KodaClientStore> store,
        bool mobile,
        std::function<void()> onDismiss) {
    return std::shared_ptr<AgentPromptProfilesPanel>(
            new AgentPromptProfilesPanel(
                    std::move(store),
                    mobile,
                    std::move(onDismiss)));
}

AgentPromptProfilesPanel::AgentPromptProfilesPanel(
        std::shared_ptr<KodaClientStore> store,
        bool mobile,
        std::function<void()> onDismiss)
    : m_store(std::move(store))
    , m_mobile(mobile)
    , m_onDismiss(std::move(onDismiss)) {
}

void AgentPromptProfilesPanel::show() {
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
    m_mode = Mode::List;
    m_loading = true;
    m_feedback.reset();
    m_feedbackText.clear();
    m_feedbackError = false;
    rebuild();
    reload();
}

void AgentPromptProfilesPanel::reload() {
    std::weak_ptr<AgentPromptProfilesPanel> weak = weak_from_this();
    m_store->refreshPromptProfiles(
            [weak](bool ok, const std::string& message) mutable {
                auto self = weak.lock();
                if (!self || !self->m_overlay ||
                    !self->m_overlay->isShowing()) {
                    return;
                }
                self->m_loading = false;
                if (!ok) {
                    self->m_feedbackText = message;
                    self->m_feedbackError = true;
                }
                self->rebuild();
            });
}

void AgentPromptProfilesPanel::openProfile(
        const std::string& profileID,
        bool readOnly) {
    m_mode = readOnly ? Mode::View : Mode::Edit;
    m_selectedID = profileID;
    m_loading = true;
    m_feedback.reset();
    m_feedbackText.clear();
    m_feedbackError = false;
    rebuild();

    std::weak_ptr<AgentPromptProfilesPanel> weak = weak_from_this();
    m_store->loadPromptProfile(
            profileID,
            [weak](bool ok,
                   const PromptProfileDetail& profile,
                   const std::string& message) mutable {
                auto self = weak.lock();
                if (!self || !self->m_overlay ||
                    !self->m_overlay->isShowing()) {
                    return;
                }
                self->m_loading = false;
                if (!ok) {
                    self->m_feedbackText = message;
                    self->m_feedbackError = true;
                    self->rebuild();
                    return;
                }
                self->m_form.name = profile.name;
                self->m_form.description = profile.description;
                self->m_form.systemPrompt = profile.systemPrompt;
                self->m_form.compactionSystemPrompt =
                        profile.compactionSystemPrompt;
                self->m_form.compactionHeadings =
                        profile.compactionHeadings;
                self->rebuild();
            });
}

void AgentPromptProfilesPanel::beginCreate() {
    m_mode = Mode::Edit;
    m_selectedID.clear();
    m_form = {};
    m_form.compactionHeadings = {""};
    m_loading = false;
    m_feedback.reset();
    m_feedbackText.clear();
    m_feedbackError = false;
    rebuild();
}

void AgentPromptProfilesPanel::updateFeedback(
        const std::string& message,
        bool error) {
    m_feedbackText = message;
    m_feedbackError = error;
    if (!m_feedback) return;
    m_feedback->setText(message);
    m_feedback->setTextColor(error ? theme::kDanger : theme::kSuccess);
}

PromptProfileDraft AgentPromptProfilesPanel::draftFromForm() const {
    PromptProfileDraft draft;
    draft.name = trimmed(m_form.name);
    draft.description = trimmed(m_form.description);
    draft.systemPrompt = trimmed(m_form.systemPrompt);
    draft.compactionSystemPrompt =
            trimmed(m_form.compactionSystemPrompt);
    for (const std::string& heading : m_form.compactionHeadings) {
        const std::string value = trimmed(heading);
        if (!value.empty()) draft.compactionHeadings.push_back(value);
    }
    return draft;
}

bool AgentPromptProfilesPanel::validate() const {
    PromptProfileDraft draft = draftFromForm();
    if (draft.name.empty() ||
        draft.name.size() > 80 ||
        draft.description.size() > 500 ||
        draft.systemPrompt.empty() ||
        draft.systemPrompt.size() > 100000 ||
        draft.compactionSystemPrompt.empty() ||
        draft.compactionSystemPrompt.size() > 100000 ||
        draft.compactionHeadings.empty() ||
        draft.compactionHeadings.size() > 12) {
        return false;
    }
    std::unordered_set<std::string> seen;
    for (const std::string& heading : draft.compactionHeadings) {
        if (heading.size() > 100 ||
            heading.find('\n') != std::string::npos ||
            heading.find('\r') != std::string::npos ||
            (!heading.empty() && heading.front() == '#') ||
            !seen.insert(heading).second) {
            return false;
        }
    }
    return true;
}

void AgentPromptProfilesPanel::save() {
    if (m_saving || m_loading) return;
    if (!validate()) {
        updateFeedback(
                "请填写完整、唯一的提示配置内容，摘要标题不要添加 # 前缀",
                true);
        return;
    }
    m_saving = true;
    updateFeedback("正在保存提示配置…", false);
    std::weak_ptr<AgentPromptProfilesPanel> weak = weak_from_this();
    m_store->savePromptProfile(
            m_selectedID,
            draftFromForm(),
            [weak](bool ok,
                   const PromptProfileDetail&,
                   const std::string& message) mutable {
                auto self = weak.lock();
                if (!self) return;
                self->m_saving = false;
                if (!ok) {
                    self->updateFeedback(message, true);
                    return;
                }
                self->m_mode = Mode::List;
                self->m_feedbackText = "提示配置已保存";
                self->m_feedbackError = false;
                self->rebuild();
            });
}

void AgentPromptProfilesPanel::removeProfile(
        const std::string& profileID) {
    if (m_deleting || profileID == "coding") return;
    m_deleting = true;
    updateFeedback("正在删除提示配置…", false);
    std::weak_ptr<AgentPromptProfilesPanel> weak = weak_from_this();
    m_store->deletePromptProfile(
            profileID,
            [weak](bool ok) {
                auto self = weak.lock();
                if (!self) return;
                self->m_deleting = false;
                if (!ok) {
                    self->updateFeedback("提示配置删除失败", true);
                    return;
                }
                self->m_feedbackText = "提示配置已删除";
                self->m_feedbackError = false;
                self->reload();
            });
}

void AgentPromptProfilesPanel::rebuild() {
    if (!m_overlay) return;
    auto panel = makeDialogPanel(m_mobile, 780.0f);
    const std::string title =
            m_mode == Mode::List
                    ? "智能体"
                    : m_mode == Mode::View
                    ? "查看提示配置"
                    : m_selectedID.empty()
                    ? "新建提示配置"
                    : "编辑提示配置";
    m_feedback = makeText(
            m_feedbackText,
            11.5f,
            m_feedbackError ? theme::kDanger : theme::kSuccess);
    std::vector<LFNode::Ptr> headerActions;
    std::function<void()> onBack;
    std::shared_ptr<LFButton> mobileSave;
    if (m_mode == Mode::List) {
        auto create = makeSettingsButton(
                "新建提示配置",
                32.0f,
                m_mobile ? theme::kAccentSoft : theme::kText,
                m_mobile ? theme::kText : 0xFFFFFFFF);
        create->setBorder(
                0.0f,
                m_mobile ? theme::kBorder : 0x00000000);
        if (m_mobile) create->setFontSize(12.0f);
        create->setOnClick(
                [weak = weak_from_this()](LFButton*) {
                    if (auto self = weak.lock()) self->beginCreate();
                });
        headerActions.push_back(create);
    } else {
        auto back = makeSettingsButton("返回列表", 32.0f);
        back->setBorder(0.0f, theme::kBorder);
        back->setBackgroundColor(
                LFButtonState::Normal,
                theme::kHover);
        if (m_mobile) back->setFontSize(12.0f);
        onBack = [weak = weak_from_this()]() {
            auto self = weak.lock();
            if (!self) return;
            self->m_mode = Mode::List;
            self->m_feedbackText.clear();
            self->m_feedbackError = false;
            self->rebuild();
        };
        back->setOnClick(
                [onBack](LFButton*) { onBack(); });
        headerActions.push_back(back);
        if (m_mode == Mode::Edit) {
            auto save = makeSettingsButton(
                    m_saving ? "保存中…" : "保存",
                    m_mobile ? 38.0f : 32.0f,
                    m_mobile ? theme::kAccentSoft : theme::kText,
                    m_mobile ? theme::kText : 0xFFFFFFFF);
            save->setBorder(
                    0.0f,
                    m_mobile ? theme::kBorder : 0x00000000);
            if (m_mobile) save->setBorderRadius(10.0f);
            save->setEnabled(!m_saving && !m_loading);
            save->setOnClick(
                    [weak = weak_from_this()](LFButton*) {
                        if (auto self = weak.lock()) self->save();
                    });
            if (m_mobile) {
                mobileSave = save;
            } else {
                headerActions.push_back(save);
            }
        }
    }
    addDialogHeader(
            panel,
            title,
            m_mode == Mode::List
                    ? "提示配置用于主对话和上下文摘要"
                    : "内置编程配置只读，自定义配置可独立维护",
            m_overlay,
            headerActions,
            m_mobile,
            onBack);
    if (mobileSave) addActionBar(panel, {mobileSave});
    addFeedbackBar(panel, m_feedback);

    std::shared_ptr<LFLinear> content;
    auto scroll = addDialogBody(panel, content);

    if (m_loading) {
        auto loading = makeBlockText(
                "正在读取提示配置…",
                13.0f,
                theme::kTextDim);
        loading->setTextHAlign(LFTextHAlign::Center);
        loading->setMargin(LFLayoutEdge::Top, 56.0f);
        content->addChild(loading);
    } else if (m_mode == Mode::List) {
        auto section = addSection(
                content,
                "提示配置",
                "内置“编程”配置不可修改或删除");
        for (const PromptProfileSummary& profile :
             m_store->promptProfiles()) {
            auto item = LFLinear::createHorizontal();
            item->matchParentWidth();
            item->wrapContentHeight();
            item->setPadding(LFLayoutEdge::All, 12.0f);
            item->setGravity(LFAlignment::Start, LFAlignment::Center);
            item->setSpacing(10.0f);
            item->setBackgroundColor(theme::kPanel);
            item->setBorder(1.0f, theme::kBorder);
            item->setBorderRadius(10.0f);
            section->addChild(item);

            auto copy = LFLinear::createVertical();
            copy->setFlexGrow(1.0f);
            copy->setFlexShrink(1.0f);
            copy->wrapContentHeight();
            copy->setSpacing(3.0f);
            std::string name = profile.name;
            if (profile.id == "coding") name += " · 默认";
            copy->addChild(makeBlockText(
                    name,
                    13.0f,
                    theme::kText,
                    LFFontWeight::Medium));
            copy->addChild(makeBlockText(
                    profile.description.empty()
                            ? "未填写描述"
                            : profile.description,
                    10.5f,
                    theme::kTextFaint));
            item->addChild(copy);

            const bool builtIn = profile.id == "coding";
            auto view = makeSettingsButton(
                    builtIn ? "查看" : "编辑",
                    30.0f);
            view->setOnClick(
                    [weak = weak_from_this(),
                     id = profile.id,
                     builtIn](LFButton*) {
                        if (auto self = weak.lock()) {
                            self->openProfile(id, builtIn);
                        }
                    });
            item->addChild(view);

            if (!builtIn) {
                auto remove = makeSettingsButton(
                        "删除",
                        30.0f,
                        theme::kBackground,
                        theme::kDanger);
                remove->setBorder(1.0f, kDangerBorder);
                auto armed = std::make_shared<bool>(false);
                remove->setOnClick(
                        [weak = weak_from_this(),
                         weakButton = std::weak_ptr<LFButton>(remove),
                         id = profile.id,
                         armed](LFButton*) {
                            auto self = weak.lock();
                            auto button = weakButton.lock();
                            if (!self || !button) return;
                            if (!*armed) {
                                *armed = true;
                                button->setText("确认删除");
                                button->setBackgroundColor(
                                        LFButtonState::Normal,
                                        theme::kDanger);
                                button->setTextColor(0xFFFFFFFF);
                                button->setBorder(0.0f, 0x00000000);
                                return;
                            }
                            button->setEnabled(false);
                            self->removeProfile(id);
                        });
                item->addChild(remove);
            }
        }
        if (m_store->promptProfiles().empty()) {
            section->addChild(makeBlockText(
                    "正在读取内置提示配置…",
                    11.5f,
                    theme::kTextFaint));
        }
    } else if (m_mode == Mode::View) {
        auto section = addSection(
                content,
                "基本信息",
                "内置配置");
        section->addChild(makeBlockText(
                m_form.name,
                14.0f,
                theme::kText,
                LFFontWeight::Medium));
        section->addChild(makeBlockText(
                m_form.description.empty()
                        ? "未填写描述"
                        : m_form.description,
                11.5f,
                theme::kTextFaint));
        addDivider(content);
        auto promptSection = addSection(content, "系统提示词");
        promptSection->addChild(makeReadonlyBlock(m_form.systemPrompt));
        addDivider(content);
        auto compactionSection =
                addSection(content, "摘要系统提示词");
        compactionSection->addChild(
                makeReadonlyBlock(m_form.compactionSystemPrompt));
        addDivider(content);
        auto headingSection =
                addSection(content, "摘要内容标题");
        for (size_t index = 0;
             index < m_form.compactionHeadings.size();
             ++index) {
            headingSection->addChild(makeBlockText(
                    "## " + m_form.compactionHeadings[index],
                    12.0f,
                    theme::kTextDim));
        }
    } else {
        auto basicSection = addSection(content, "基本信息");
        auto basicGrid = makeGrid(m_mobile);
        auto nameInput = makeInput(
                m_form.name,
                "例如：代码审查");
        nameInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.name = value;
                    }
                });
        basicGrid->addChild(makeField("名称", nameInput));
        auto descriptionInput = makeInput(
                m_form.description,
                "说明这个配置适合什么场景");
        descriptionInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.description = value;
                    }
                });
        basicGrid->addChild(makeField("描述", descriptionInput));
        basicSection->addChild(basicGrid);

        addDivider(content);
        auto systemSection = addSection(
                content,
                "系统提示词",
                "用于主对话 Agent");
        auto systemInput = makeTextArea(
                m_form.systemPrompt,
                "定义角色、工作方式和行为边界",
                m_mobile ? 120.0f : 150.0f);
        systemInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.systemPrompt = value;
                    }
                });
        systemSection->addChild(systemInput);

        addDivider(content);
        auto compactionSection = addSection(
                content,
                "摘要系统提示词",
                "仅用于生成上下文摘要");
        auto compactionInput = makeTextArea(
                m_form.compactionSystemPrompt,
                "定义摘要器角色、场景关注点和信息取舍",
                m_mobile ? 110.0f : 130.0f);
        compactionInput->setOnChange(
                [weak = weak_from_this()](const std::string& value) {
                    if (auto self = weak.lock()) {
                        self->m_form.compactionSystemPrompt = value;
                    }
                });
        compactionSection->addChild(compactionInput);

        addDivider(content);
        auto headingSection =
                addSection(content, "摘要内容标题");
        if (m_form.compactionHeadings.size() < 12) {
            auto addHeading = makeSettingsButton("添加标题", 32.0f);
            addHeading->setAlignSelf(LFAlign::FlexEnd);
            addHeading->setOnClick(
                    [weak = weak_from_this()](LFButton*) {
                        if (auto self = weak.lock()) {
                            self->m_form.compactionHeadings.push_back("");
                            self->rebuild();
                        }
                    });
            headingSection->addChild(addHeading);
        }
        for (size_t index = 0;
             index < m_form.compactionHeadings.size();
             ++index) {
            auto row = LFLinear::createHorizontal();
            row->matchParentWidth();
            row->wrapContentHeight();
            row->setGravity(LFAlignment::Start, LFAlignment::Center);
            row->setSpacing(8.0f);
            headingSection->addChild(row);
            row->addChild(makeText(
                    "##",
                    12.0f,
                    theme::kTextFaint));
            auto headingInput = makeInput(
                    m_form.compactionHeadings[index],
                    "例如：人物状态");
            headingInput->setFlexGrow(1.0f);
            headingInput->setFlexShrink(1.0f);
            headingInput->setOnChange(
                    [weak = weak_from_this(),
                     index](const std::string& value) {
                        auto self = weak.lock();
                        if (!self ||
                            index >=
                                    self->m_form
                                            .compactionHeadings.size()) {
                            return;
                        }
                        self->m_form.compactionHeadings[index] = value;
                    });
            row->addChild(headingInput);
            auto remove = makeSettingsButton(
                    "删除",
                    40.0f,
                    0x00000000,
                    theme::kDanger);
            remove->setBorder(0.0f, 0x00000000);
            remove->setOnClick(
                    [weak = weak_from_this(), index](LFButton*) {
                        auto self = weak.lock();
                        if (!self) return;
                        auto& headings =
                                self->m_form.compactionHeadings;
                        if (index < headings.size()) {
                            headings.erase(
                                    headings.begin() +
                                    static_cast<std::ptrdiff_t>(index));
                        }
                        if (headings.empty()) headings.push_back("");
                        self->rebuild();
                    });
            row->addChild(remove);
        }
    }

    panel->setOnKeyDown(
            [weak = weak_from_this()](LFKeyEvent& event) {
                if (event.keyCode != LFKeyCode::Escape) return;
                auto self = weak.lock();
                if (!self) return;
                if (self->m_mode != Mode::List) {
                    self->m_mode = Mode::List;
                    self->m_feedbackText.clear();
                    self->m_feedbackError = false;
                    self->rebuild();
                } else if (self->m_overlay) {
                    self->m_overlay->dismiss();
                }
                event.stopPropagation();
            });
    m_overlay->show(panel, LFBoxAlign::Center);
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
