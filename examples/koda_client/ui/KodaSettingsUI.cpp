#include "KodaSettingsUI.h"

#include "KodaUI.h"
#include "LFCheckbox.h"
#include "view/base/LFInput.h"
#include "view/base/LFText.h"
#include "view/base/LFTextArea.h"
#include "view/layout/LFBox.h"
#include "view/layout/LFLinear.h"
#include "view/wrapped/LFButton.h"
#include "view/wrapped/LFScrollView.h"

#include <algorithm>
#include <functional>
#include <string>
#include <utility>
#include <vector>

namespace koda_client::settings_ui {

constexpr float kPanelRadius = 16.0f;

using namespace ui;

std::shared_ptr<LFButton> makeSettingsButton(
        const std::string& label,
        float height,
        uint32_t background,
        uint32_t textColor) {
    return ui::makeButton(
            label,
            height,
            background,
            textColor,
            13.0f,
            13.0f);
}

std::shared_ptr<LFText> makeCenteredText(
        const std::string& value,
        float fontSize,
        uint32_t color,
        LFFontWeight weight,
        float height) {
    auto text = makeText(value, fontSize, color, weight);
    text->setLineHeight(1.0f);
    text->setHeight(height);
    text->setTextVAlign(LFTextVAlign::Center);
    return text;
}

std::shared_ptr<LFLinear> makePillLabel(
        const std::string& value,
        float height,
        uint32_t background,
        uint32_t textColor,
        float fontSize) {
    auto pill = LFLinear::createHorizontal();
    pill->wrapContentWidth();
    pill->setHeight(height);
    pill->setPadding(LFLayoutEdge::Horizontal, 7.0f);
    pill->setGravity(LFAlignment::Start, LFAlignment::Center);
    pill->setBackgroundColor(background);
    pill->setBorderRadius(height * 0.5f);
    pill->addChild(makeCenteredText(
            value,
            fontSize,
            textColor,
            LFFontWeight::Medium,
            height));
    return pill;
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
        bool password) {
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
        float height) {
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
        const std::string& hint) {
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
        const std::string& subtitle) {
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
        const std::vector<LFNode::Ptr>& actions,
        bool mobile,
        std::function<void()> onBack) {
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


} // namespace koda_client::settings_ui
