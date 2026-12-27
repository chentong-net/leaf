#include "KodaUI.h"

#include "view/base/LFImage.h"
#include "view/base/LFText.h"
#include "view/wrapped/LFButton.h"

#include <utility>

namespace koda_client::ui {

void clearChildren(const LFNode::Ptr& node) {
    if (!node) return;
    const auto children = node->getChildren();
    for (const LFNode::Ptr& child : children) {
        node->removeChild(child);
    }
}

std::string trimmed(const std::string& value) {
    const size_t begin = value.find_first_not_of(" \t\r\n");
    if (begin == std::string::npos) return {};
    const size_t end = value.find_last_not_of(" \t\r\n");
    return value.substr(begin, end - begin + 1);
}

std::shared_ptr<LFText> makeText(
        const std::string& value,
        float size,
        uint32_t color,
        LFFontWeight weight) {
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
        float size,
        uint32_t color,
        LFFontWeight weight) {
    auto text = makeText(value, size, color, weight);
    text->matchParentWidth();
    text->wrapContentHeight();
    return text;
}

std::shared_ptr<LFButton> makeButton(
        const std::string& label,
        float height,
        uint32_t background,
        uint32_t textColor,
        float fontSize,
        float horizontalPadding) {
    auto button = LFButton::create(label);
    button->setHeight(height);
    button->setBackgroundColor(LFButtonState::Normal, background);
    button->setBackgroundColor(LFButtonState::Pressed, theme::kHover);
    button->setBackgroundColor(LFButtonState::Disabled, theme::kHover);
    button->setTextColor(textColor);
    button->setFontSize(fontSize);
    button->setFontWeight(LFFontWeight::Medium);
    button->setBorder(1.0f, theme::kBorder);
    button->setBorderRadius(9.0f);
    button->setPadding(LFLayoutEdge::Horizontal, horizontalPadding);
    return button;
}

std::shared_ptr<LFImage> makeIcon(
        const std::string& path,
        float size) {
    auto image = std::make_shared<LFImage>();
    image->setSrc(path);
    image->setWidth(size);
    image->setHeight(size);
    image->setFit(LFImageFit::Contain);
    return image;
}

std::shared_ptr<LFButton> makeIconButton(
        const std::string& iconPath,
        float buttonSize,
        float iconSize,
        uint32_t background,
        uint32_t pressedBackground,
        uint32_t borderColor,
        float borderRadius) {
    auto button = LFButton::create();
    button->setWidth(buttonSize);
    button->setHeight(buttonSize);
    button->setBackgroundColor(LFButtonState::Normal, background);
    button->setBackgroundColor(LFButtonState::Pressed, pressedBackground);
    button->setBackgroundColor(LFButtonState::Disabled, theme::kHover);
    button->setBorder(borderColor == 0 ? 0.0f : 1.0f, borderColor);
    button->setBorderRadius(borderRadius);
    button->setPadding(LFLayoutEdge::All, 0.0f);
    button->setClickEffect(LFClickEffect::None);
    button->addChild(
            makeIcon(iconPath, iconSize),
            LFBoxAlign::Center);
    return button;
}

} // namespace koda_client::ui
