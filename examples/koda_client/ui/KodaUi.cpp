#include "KodaUi.h"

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

} // namespace koda_client::ui
