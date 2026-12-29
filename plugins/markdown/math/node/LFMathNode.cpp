#include "LFMathNode.h"

#include "../font/LFMathFont.h"
#include "../layout/LFMathLayout.h"
#include "../parser/LFMathParser.h"
#include "text/LFFont.h"
#include "view/base/LFText.h"

#include <algorithm>
#include <utility>

LFMathNode::Ptr LFMathNode::create(const std::string& expression,
                                   float fontSize,
                                   uint32_t color,
                                   LFMathStyle style,
                                   float maxWidth) {
    LFMathParseResult parsed = LFMathParser::parse(expression);
    if (!parsed.ok()) return nullptr;
    LFMathLayoutOptions options;
    options.fontSize = fontSize;
    options.style = style;
    LFMathLayout layout = LFMathLayoutBuilder::build(parsed.root, options);
    if (maxWidth > 0.0f && layout.width > maxWidth) {
        // 单行公式超过可用宽度时先等比缩小到视口以内，避免左右被裁剪；
        // 缩放通过重新按有效字号布局完成，保证上下标与规则线的比例一致。
        options.fontSize = std::max(1.0f, fontSize * maxWidth / layout.width);
        layout = LFMathLayoutBuilder::build(parsed.root, options);
    }
    if (layout.items.empty()) return nullptr;
    return Ptr(new LFMathNode(layout, color));
}

LFMathNode::LFMathNode(const LFMathLayout& layout, uint32_t color)
    : m_width(layout.width)
    , m_ascent(layout.ascent)
    , m_descent(layout.descent) {
    setWidth(std::max(1.0f, m_width));
    setHeight(std::max(1.0f, m_ascent + m_descent));
    setLayoutBaselineFunction([this](const LFBaselineInput&) {
        return m_ascent;
    });

    for (const LFMathItem& item : layout.items) {
        if (item.type == LFMathItemType::Rule) {
            auto rule = LFBox::create();
            rule->setWidth(std::max(0.5f, item.width));
            rule->setHeight(std::max(1.0f, item.height));
            rule->setBackgroundColor(color);
            LFBox::addChild(rule, LFBoxAlign::TopLeft, item.x, item.y);
            continue;
        }
        auto text = std::make_shared<LFText>();
        text->wrapContentWidth();
        text->wrapContentHeight();
        text->setFontSize(std::max(1.0f, item.fontSize));
        text->setLineHeight(1.0f);
        text->setTextColor(color);
        text->setText(item.text);
        float baselineFromTop = 0.0f;
        if (item.type == LFMathItemType::Glyph && item.mathFont) {
            text->setFontFamily(kLFMathFontFamily);
            baselineFromTop = LFMathFont::ascent(item.codepoint, item.fontSize);
        } else {
            baselineFromTop = 0.82f * item.fontSize;
        }
        LFBox::addChild(text, LFBoxAlign::TopLeft, item.x, item.y - baselineFromTop);
    }
}
