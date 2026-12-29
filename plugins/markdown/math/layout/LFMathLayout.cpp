#include "LFMathLayout.h"

#include "../font/LFMathFont.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <string>
#include <vector>

namespace {

constexpr float kBarAccentClearance = 0.03f;

struct Box {
    float width = 0.0f;
    float ascent = 0.0f;
    float descent = 0.0f;
    std::vector<LFMathItem> items;
};

void appendBox(Box& target, const Box& source, float dx, float dy) {
    for (LFMathItem item : source.items) {
        item.x += dx;
        item.y += dy;
        target.items.push_back(std::move(item));
    }
}

LFMathItem glyphItem(uint32_t cp, float x, float y, float fontSize) {
    LFMathItem item;
    item.type = LFMathItemType::Glyph;
    item.codepoint = cp;
    item.text = LFMathFont::encodeUtf8(cp);
    item.x = x;
    item.y = y;
    item.fontSize = fontSize;
    item.width = LFMathFont::advance(cp, fontSize);
    item.height = LFMathFont::ascent(cp, fontSize) + LFMathFont::descent(cp, fontSize);
    item.mathAscent = LFMathFont::ascent(cp, fontSize);
    item.mathFont = true;
    return item;
}

uint32_t decodeFirst(std::string_view text, size_t& offset) {
    if (offset >= text.size()) return 0;
    const unsigned char first = static_cast<unsigned char>(text[offset]);
    size_t length = 1;
    if ((first & 0xE0) == 0xC0) length = 2;
    else if ((first & 0xF0) == 0xE0) length = 3;
    else if ((first & 0xF8) == 0xF0) length = 4;
    length = std::min(length, text.size() - offset);
    uint32_t cp = length == 1 ? first : first & ((1u << (7 - length)) - 1);
    for (size_t i = 1; i < length; ++i) cp = (cp << 6) | (static_cast<unsigned char>(text[offset + i]) & 0x3F);
    offset += length;
    return cp;
}

LFMathRole roleOf(const LFMathExpressionPtr& node) {
    if (!node) return LFMathRole::Ordinary;
    if (node->type == LFMathExpressionType::Symbol) return static_cast<LFMathRole>(node->role);
    if (node->type == LFMathExpressionType::OperatorName) {
        return static_cast<LFMathRole>(node->role);
    }
    if ((node->type == LFMathExpressionType::Scripts || node->type == LFMathExpressionType::Limits) && !node->children.empty()) {
        return roleOf(node->children.front());
    }
    if (node->type == LFMathExpressionType::Style && !node->children.empty()) return roleOf(node->children.front());
    if (node->type == LFMathExpressionType::Row) {
        if (node->role != 0) return static_cast<LFMathRole>(node->role);
        for (const auto& child : node->children) {
            if (child && child->type != LFMathExpressionType::Space) return roleOf(child);
        }
    }
    if (node->type == LFMathExpressionType::Delimited) return LFMathRole::Inner;
    return LFMathRole::Ordinary;
}

float spacingMu(LFMathRole previous, LFMathRole current, LFMathStyle style) {
    // TeX 的八类数学原子间距表，单位为 mu（18 mu = 1 em）。行、列依次为
    // Ordinary、Operator、Binary、Relation、Open、Close、Punctuation、Inner。
    // Script/ScriptScript 中带括号的 medium、thick 间距会被省略，因此单独保存。
    static constexpr unsigned char kDisplayText[8][8] = {
        {0, 3, 4, 5, 0, 0, 0, 3},
        {3, 3, 0, 5, 0, 0, 0, 3},
        {4, 4, 0, 0, 4, 0, 0, 4},
        {5, 5, 0, 0, 5, 0, 0, 5},
        {0, 0, 0, 0, 0, 0, 0, 0},
        {0, 3, 4, 5, 0, 0, 0, 3},
        {3, 3, 0, 3, 3, 3, 3, 3},
        {3, 3, 4, 5, 3, 0, 3, 3}
    };
    static constexpr unsigned char kScript[8][8] = {
        {0, 3, 0, 0, 0, 0, 0, 0},
        {3, 3, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0},
        {0, 3, 0, 0, 0, 0, 0, 0},
        {0, 0, 0, 0, 0, 0, 0, 0},
        {0, 3, 0, 0, 0, 0, 0, 0}
    };
    const bool scriptStyle = style == LFMathStyle::Script || style == LFMathStyle::ScriptScript;
    const auto& table = scriptStyle ? kScript : kDisplayText;
    return static_cast<float>(
            table[static_cast<size_t>(previous)][static_cast<size_t>(current)]);
}

class Builder {
public:
    explicit Builder(float baseFontSize) : m_baseSize(baseFontSize) {}

    Box layout(const LFMathExpressionPtr& node, LFMathStyle style, LFMathVariant variant) {
        if (!node) return {};
        const float size = m_baseSize * LFMathFont::styleScale(style);
        switch (node->type) {
            case LFMathExpressionType::Row: return layoutRow(*node, style, variant);
            case LFMathExpressionType::Symbol: return layoutSymbol(*node, style, variant);
            case LFMathExpressionType::OperatorName: return layoutOperatorName(*node, style);
            case LFMathExpressionType::Space: {
                Box box;
                box.width = node->spaceEm * size;
                return box;
            }
            case LFMathExpressionType::Style: {
                if (node->children.empty()) return {};
                const LFMathStyle childStyle = node->forceStyle ? node->style : style;
                const LFMathVariant childVariant = node->variant != LFMathVariant::Normal ? node->variant : variant;
                return layout(node->children.front(), childStyle, childVariant);
            }
            case LFMathExpressionType::Fraction: return layoutFraction(*node, style, variant);
            case LFMathExpressionType::Sqrt: return layoutSqrt(*node, style, variant);
            case LFMathExpressionType::Scripts: return layoutScripts(*node, style, variant);
            case LFMathExpressionType::Limits: {
                if (style == LFMathStyle::Display) return layoutLimits(*node, style, variant);
                return layoutScripts(*node, style, variant);
            }
            case LFMathExpressionType::Delimited: return layoutDelimited(*node, style, variant);
            case LFMathExpressionType::Matrix: return layoutMatrix(*node, style, variant);
            case LFMathExpressionType::Accent: return layoutAccent(*node, style, variant);
            case LFMathExpressionType::Overline: return layoutLine(*node, style, variant, true);
            case LFMathExpressionType::Underline: return layoutLine(*node, style, variant, false);
            case LFMathExpressionType::Text: return layoutText(*node, style);
        }
        return {};
    }

private:
    float m_baseSize = 16.0f;

    static LFMathStyle scriptStyle(LFMathStyle style) {
        return (style == LFMathStyle::Display || style == LFMathStyle::Text)
                ? LFMathStyle::Script : LFMathStyle::ScriptScript;
    }

    static LFMathStyle fractionChildStyle(LFMathStyle style) {
        if (style == LFMathStyle::Display) return LFMathStyle::Text;
        if (style == LFMathStyle::Text) return LFMathStyle::Script;
        return LFMathStyle::ScriptScript;
    }

    Box layoutSymbol(const LFMathExpression& node, LFMathStyle style, LFMathVariant inheritedVariant) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        LFMathVariant variant = node.variant != LFMathVariant::Normal ? node.variant : inheritedVariant;
        uint32_t cp = node.codepoint;
        if (variant == LFMathVariant::Normal) {
            if ((cp >= 'A' && cp <= 'Z') || (cp >= 'a' && cp <= 'z')) {
                // 拉丁变量采用 TeX 约定的数学斜体；显式正体样式由 variant==Roman 保留。
                cp = LFMathFont::styledCodepoint(cp, LFMathVariant::Italic);
            }
        } else {
            cp = LFMathFont::styledCodepoint(cp, variant);
        }
        Box box;
        if (!LFMathFont::hasGlyph(cp)) {
            // Script 小写字母在该字体 cmap 中没有独立编码，退回数学斜体，
            // 避免显示为直立正文或借助不存在的代理码点渲染缺字方框。
            const uint32_t original = node.codepoint;
            if ((original >= 'A' && original <= 'Z') || (original >= 'a' && original <= 'z')) {
                cp = LFMathFont::styledCodepoint(original, LFMathVariant::Italic);
            } else {
                cp = original;
            }
        }
        box.width = LFMathFont::advance(cp, size);
        box.ascent = LFMathFont::ascent(cp, size);
        box.descent = LFMathFont::descent(cp, size);
        box.items.push_back(glyphItem(cp, 0.0f, 0.0f, size));
        return box;
    }

    Box layoutOperatorName(const LFMathExpression& node, LFMathStyle style) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        const float unitScale = size / LFMathFont::kUnitsPerEm;
        float width = 0.0f;
        float ascent = 0.0f;
        float descent = 0.0f;
        for (const unsigned char codepoint : node.text) {
            const LFMathGlyphMetrics metrics = LFMathFont::metrics(codepoint);
            width += static_cast<float>(metrics.advance) * unitScale;
            ascent = std::max(ascent, static_cast<float>(metrics.yMax) * unitScale);
            descent = std::max(descent, static_cast<float>(-metrics.yMin) * unitScale);
        }
        // 多字母函数名必须作为同一个字形运行交给 LFText。逐字创建节点时，
        // Script 字号下各字形的墨迹裁剪和像素取整会独立发生，造成 s、i、n
        // 之间的基线抖动；单个运行由渲染层统一执行一次基线定位。
        LFMathItem item;
        item.type = LFMathItemType::GlyphRun;
        item.text = node.text;
        item.width = width;
        item.height = ascent + descent;
        item.fontSize = size;
        item.mathAscent = ascent;
        item.mathFont = true;
        Box box;
        box.width = width;
        box.ascent = ascent;
        box.descent = descent;
        box.items.push_back(std::move(item));
        return box;
    }

    Box layoutRow(const LFMathExpression& node, LFMathStyle style, LFMathVariant variant) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        Box result;
        float cursor = 0.0f;
        LFMathRole previous = LFMathRole::Ordinary;
        bool hasPrevious = false;
        for (const auto& child : node.children) {
            if (!child) continue;
            if (child->type == LFMathExpressionType::Space) {
                cursor += child->spaceEm * size;
                continue;
            }
            Box part = layout(child, style, variant);
            LFMathRole current = roleOf(child);
            if (current == LFMathRole::Binary &&
                (!hasPrevious || previous == LFMathRole::Binary || previous == LFMathRole::Operator ||
                 previous == LFMathRole::Relation || previous == LFMathRole::Open || previous == LFMathRole::Punctuation)) {
                current = LFMathRole::Ordinary;
            }
            if (hasPrevious) cursor += spacingMu(previous, current, style) * size / 18.0f;
            appendBox(result, part, cursor, 0.0f);
            result.width = std::max(result.width, cursor + part.width);
            result.ascent = std::max(result.ascent, part.ascent);
            result.descent = std::max(result.descent, part.descent);
            cursor += part.width;
            previous = current;
            hasPrevious = true;
        }
        result.width = std::max(result.width, cursor);
        return result;
    }

    Box layoutFraction(const LFMathExpression& node, LFMathStyle style, LFMathVariant variant) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        const LFMathStyle childStyle = fractionChildStyle(style);
        Box numerator = layout(node.numerator, childStyle, variant);
        Box denominator = layout(node.denominator, childStyle, variant);
        if (node.limits) {
            // \\binom：不画分数线，上下两部分紧贴数学轴排列。
            const float gap = 0.16f * size;
            const float numY = -(numerator.descent + gap * 0.5f);
            const float denY = gap * 0.5f + denominator.ascent;
            Box box;
            box.width = std::max(numerator.width, denominator.width) + 0.24f * size;
            box.ascent = std::max(0.0f, -numY + numerator.ascent);
            box.descent = std::max(0.0f, denY + denominator.descent);
            appendBox(box, numerator, (box.width - numerator.width) * 0.5f, numY);
            appendBox(box, denominator, (box.width - denominator.width) * 0.5f, denY);
            return box;
        }
        const bool display = style == LFMathStyle::Display;
        const float axis = LFMathFont::kAxisRatio * size;
        const float thickness = std::max(1.0f, LFMathFont::kFractionRuleRatio * size);
        const float gap = (display ? LFMathFont::kFractionDisplayGapMin : LFMathFont::kFractionGapMin) * size;
        const float numeratorShift = (display ? LFMathFont::kFractionDisplayNumeratorShift : LFMathFont::kFractionNumeratorShift) * size;
        const float denominatorShift = (display ? LFMathFont::kFractionDisplayDenominatorShift : LFMathFont::kFractionDenominatorShift) * size;
        const float numY = -std::max(numeratorShift, numerator.descent + axis + thickness * 0.5f + gap);
        const float denY = std::max(denominatorShift, denominator.ascent - axis + thickness * 0.5f + gap);
        const float horizontalPad = 0.08f * size;
        Box box;
        box.width = std::max(numerator.width, denominator.width) + horizontalPad * 2.0f;
        box.ascent = std::max(-numY + numerator.ascent, axis + thickness * 0.5f);
        box.descent = std::max(denY + denominator.descent, axis + thickness * 0.5f);
        appendBox(box, numerator, (box.width - numerator.width) * 0.5f, numY);
        appendBox(box, denominator, (box.width - denominator.width) * 0.5f, denY);
        LFMathItem rule;
        rule.type = LFMathItemType::Rule;
        rule.x = 0.0f;
        rule.y = -axis - thickness * 0.5f;
        rule.width = box.width;
        rule.height = thickness;
        box.items.push_back(rule);
        return box;
    }

    Box layoutSqrt(const LFMathExpression& node, LFMathStyle style, LFMathVariant variant) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        Box radicand = layout(node.radicand, style, variant);
        const float thickness = std::max(1.0f, LFMathFont::kRadicalRuleRatio * size);
        const float gap = (style == LFMathStyle::Display ? LFMathFont::kRadicalDisplayGap : LFMathFont::kRadicalVerticalGap) * size;
        const float top = -(radicand.ascent + gap + thickness);
        const float needed = -top + std::max(radicand.descent, 0.12f * size);
        const float radicalFontSize = std::max(size * 0.8f, needed);
        const LFMathGlyphMetrics radicalMetrics = LFMathFont::metrics(0x221A);
        const float radicalAscent = LFMathFont::ascent(0x221A, radicalFontSize);
        const float radicalDescent = LFMathFont::descent(0x221A, radicalFontSize);
        const float radicalBaseline = top + radicalAscent;
        const float radicalRight = std::max(LFMathFont::advance(0x221A, radicalFontSize),
                static_cast<float>(radicalMetrics.xMax) * radicalFontSize / LFMathFont::kUnitsPerEm);
        float rootOffset = 0.0f;
        Box degree;
        if (node.superscript) {
            degree = layout(node.superscript, scriptStyle(style), variant);
            rootOffset = std::max(0.0f, degree.width * 0.55f);
        }
        const float radicandX = rootOffset + radicalRight + 0.05f * size;
        const float tail = 0.08f * size;
        Box box;
        box.width = radicandX + radicand.width + tail;
        box.ascent = std::max(radicand.ascent + gap + thickness, -top + (node.superscript ? degree.ascent + 0.08f * size : 0.0f));
        box.descent = std::max(radicand.descent, std::max(radicalBaseline + radicalDescent, 0.0f));
        box.items.push_back(glyphItem(0x221A, rootOffset, radicalBaseline, radicalFontSize));
        appendBox(box, radicand, radicandX, 0.0f);
        LFMathItem rule;
        rule.type = LFMathItemType::Rule;
        rule.x = rootOffset + radicalRight - 0.03f * size;
        rule.y = top;
        rule.width = box.width - rule.x;
        rule.height = thickness;
        box.items.push_back(rule);
        if (node.superscript) {
            const float degreeBaseline = top - 0.03f * size;
            appendBox(box, degree, 0.0f, degreeBaseline);
            box.ascent = std::max(box.ascent, -degreeBaseline + degree.ascent);
        }
        return box;
    }

    Box layoutScripts(const LFMathExpression& node, LFMathStyle style, LFMathVariant variant) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        Box base = node.children.empty() ? Box{} : layout(node.children.front(), style, variant);
        Box sup = node.superscript ? layout(node.superscript, scriptStyle(style), variant) : Box{};
        Box sub = node.subscript ? layout(node.subscript, scriptStyle(style), variant) : Box{};
        const float gap = 0.04f * size;
        float supY = -std::max(LFMathFont::kSuperscriptShift * size, sup.descent + 0.06f * size);
        float subY = std::max(LFMathFont::kSubscriptShift * size, sub.ascent + 0.05f * size);
        if (node.superscript && node.subscript) {
            const float supBottom = supY + sup.descent;
            const float subTop = subY - sub.ascent;
            const float requiredGap = LFMathFont::kSubSupGapMin * size;
            const float overlap = requiredGap - (subTop - supBottom);
            if (overlap > 0.0f) {
                subY += overlap * 0.5f;
                supY -= overlap * 0.5f;
            }
        }
        const float scriptX = base.width + gap;
        const float scriptWidth = std::max(sup.width, sub.width);
        Box box;
        box.width = base.width + (node.superscript || node.subscript ? gap + scriptWidth : 0.0f);
        box.ascent = std::max(base.ascent, std::max(node.superscript ? -supY + sup.ascent : 0.0f, node.subscript ? -subY + sub.ascent : 0.0f));
        box.descent = std::max(base.descent, std::max(node.superscript ? supY + sup.descent : 0.0f, node.subscript ? subY + sub.descent : 0.0f));
        appendBox(box, base, 0.0f, 0.0f);
        if (node.superscript) appendBox(box, sup, scriptX, supY);
        if (node.subscript) appendBox(box, sub, scriptX, subY);
        return box;
    }

    Box layoutLimits(const LFMathExpression& node, LFMathStyle style, LFMathVariant variant) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        Box base = node.children.empty() ? Box{} : layout(node.children.front(), style, variant);
        Box sup = node.superscript ? layout(node.superscript, scriptStyle(style), variant) : Box{};
        Box sub = node.subscript ? layout(node.subscript, scriptStyle(style), variant) : Box{};
        float supY = 0.0f;
        float subY = 0.0f;
        if (node.superscript) supY = -base.ascent - 0.12f * size - sup.descent;
        if (node.subscript) subY = base.descent + 0.10f * size + sub.ascent;
        Box box;
        box.width = std::max(base.width, std::max(sup.width, sub.width));
        box.ascent = base.ascent;
        box.descent = base.descent;
        appendBox(box, base, (box.width - base.width) * 0.5f, 0.0f);
        if (node.superscript) {
            appendBox(box, sup, (box.width - sup.width) * 0.5f, supY);
            box.ascent = std::max(box.ascent, -supY + sup.ascent);
        }
        if (node.subscript) {
            appendBox(box, sub, (box.width - sub.width) * 0.5f, subY);
            box.descent = std::max(box.descent, subY + sub.descent);
        }
        return box;
    }

    Box layoutDelimiter(const std::string& delimiter, const Box& content, float size) {
        if (delimiter.empty()) return {};
        size_t offset = 0;
        const uint32_t cp = decodeFirst(delimiter, offset);
        const LFMathGlyphMetrics metrics = LFMathFont::metrics(cp);
        const float naturalHeight = std::max(0.2f, (static_cast<float>(metrics.yMax - metrics.yMin)) / LFMathFont::kUnitsPerEm);
        const float targetHeight = content.ascent + content.descent + 0.12f * size;
        const float delimiterSize = std::max(size, targetHeight / naturalHeight);
        const float delimiterAscent = LFMathFont::ascent(cp, delimiterSize);
        const float delimiterDescent = LFMathFont::descent(cp, delimiterSize);
        const float desiredCenter = (content.descent - content.ascent) * 0.5f;
        const float glyphCenter = (delimiterDescent - delimiterAscent) * 0.5f;
        const float baseline = desiredCenter - glyphCenter;
        Box box;
        box.width = LFMathFont::advance(cp, delimiterSize);
        box.ascent = std::max(0.0f, -baseline + delimiterAscent);
        box.descent = std::max(0.0f, baseline + delimiterDescent);
        box.items.push_back(glyphItem(cp, 0.0f, baseline, delimiterSize));
        return box;
    }

    Box layoutDelimited(const LFMathExpression& node, LFMathStyle style, LFMathVariant variant) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        Box content;
        for (const auto& child : node.children) {
            Box part = layout(child, style, variant);
            Box next;
            appendBox(next, content, 0.0f, 0.0f);
            appendBox(next, part, content.width, 0.0f);
            next.width = content.width + part.width;
            next.ascent = std::max(content.ascent, part.ascent);
            next.descent = std::max(content.descent, part.descent);
            content = std::move(next);
        }
        Box left = layoutDelimiter(node.leftDelimiter, content, size);
        Box right = layoutDelimiter(node.rightDelimiter, content, size);
        const float gap = 0.05f * size;
        Box box;
        box.width = left.width + (left.width > 0.0f ? gap : 0.0f) + content.width + (right.width > 0.0f ? gap : 0.0f) + right.width;
        box.ascent = std::max({left.ascent, right.ascent, content.ascent});
        box.descent = std::max({left.descent, right.descent, content.descent});
        float cursor = 0.0f;
        appendBox(box, left, 0.0f, 0.0f);
        cursor += left.width;
        if (left.width > 0.0f) cursor += gap;
        appendBox(box, content, cursor, 0.0f);
        cursor += content.width;
        if (right.width > 0.0f) cursor += gap;
        appendBox(box, right, cursor, 0.0f);
        return box;
    }

    Box layoutAccent(const LFMathExpression& node, LFMathStyle style, LFMathVariant variant) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        Box base = node.children.empty() ? Box{} : layout(node.children.front(), style, variant);
        uint32_t accent = 0x02C6;
        bool stretch = false;
        if (node.accent == "tilde" || node.accent == "widetilde") accent = 0x02DC;
        else if (node.accent == "bar") accent = 0x00AF;
        else if (node.accent == "dot") accent = 0x02D9;
        else if (node.accent == "ddot") accent = 0x00A8;
        else if (node.accent == "check") accent = 0x02C7;
        else if (node.accent == "breve") accent = 0x02D8;
        else if (node.accent == "acute") accent = 0x00B4;
        else if (node.accent == "grave") accent = 0x0060;
        else if (node.accent == "vec") accent = 0x20D7;
        if (node.accent == "widehat" || node.accent == "widetilde") stretch = true;
        float accentSize = size;
        if (stretch) {
            const float natural = std::max(0.1f, LFMathFont::advance(accent, size));
            accentSize = size * std::min(2.5f, std::max(1.0f, base.width / natural));
        }
        // 重音轮廓可能整体位于自身基线上方（例如 U+00AF），组合符还可能具有
        // 零 advance 与负的横向边界（例如 U+20D7）。定位必须使用实际墨迹边界：
        // 以 advance 居中会把组合符移出基字，以 descent 计算间距则会把已经画在
        // 自身基线上方的字形再次上移。
        const LFMathGlyphMetrics accentMetrics = LFMathFont::metrics(accent);
        const float unitScale = accentSize / LFMathFont::kUnitsPerEm;
        const float accentAdvance = LFMathFont::advance(accent, accentSize);
        const float inkLeft = static_cast<float>(accentMetrics.xMin) * unitScale;
        const float inkRight = static_cast<float>(accentMetrics.xMax) * unitScale;
        const float inkBottom = static_cast<float>(accentMetrics.yMin) * unitScale;
        const float inkTop = static_cast<float>(accentMetrics.yMax) * unitScale;
        const float inkWidth = std::max(0.0f, inkRight - inkLeft);
        // 字形以自身基线上方的 yMin 定义重音轮廓。按字体的 AccentBaseHeight，
        // 最多允许重音占用 min(基字高度, AccentBaseHeight) 的顶部空间；减去这部
        // 分重叠后得到实际墨迹间隙。该计算同时保留短基字与高基字的视觉差异；
        // 间隙按基字号计算，避免等比伸展重音时同时放大留白。
        const float overlap = std::min(base.ascent, LFMathFont::kAccentBaseHeight * size);
        const float designInkBottom = static_cast<float>(accentMetrics.yMin) * size /
                LFMathFont::kUnitsPerEm;
        // 平直横线没有帽形和箭头的视觉高度，额外留出少量净空以避开斜体字上沿。
        const float opticalClearance = node.accent == "bar"
                ? kBarAccentClearance * size
                : 0.0f;
        const float gap = std::max(0.0f, designInkBottom - overlap) + opticalClearance;
        const float baseline = -base.ascent - gap + inkBottom;
        Box box;
        box.width = std::max({base.width, accentAdvance, inkWidth});
        box.ascent = std::max(base.ascent, -baseline + inkTop);
        box.descent = base.descent;
        appendBox(box, base, (box.width - base.width) * 0.5f, 0.0f);
        const float accentX = (box.width - inkWidth) * 0.5f - inkLeft;
        box.items.push_back(glyphItem(accent, accentX, baseline, accentSize));
        return box;
    }

    Box layoutLine(const LFMathExpression& node, LFMathStyle style, LFMathVariant variant, bool over) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        Box base = node.children.empty() ? Box{} : layout(node.children.front(), style, variant);
        const float thickness = std::max(1.0f, 0.04f * size);
        const float gap = 0.08f * size;
        Box box;
        box.width = base.width;
        box.ascent = base.ascent;
        box.descent = base.descent;
        appendBox(box, base, 0.0f, 0.0f);
        LFMathItem rule;
        rule.type = LFMathItemType::Rule;
        rule.x = 0.0f;
        rule.width = base.width;
        rule.height = thickness;
        if (over) {
            rule.y = -base.ascent - gap - thickness;
            box.ascent = std::max(box.ascent, base.ascent + gap + thickness);
        } else {
            rule.y = base.descent + gap;
            box.descent = std::max(box.descent, base.descent + gap + thickness);
        }
        box.items.push_back(rule);
        return box;
    }

    Box layoutMatrix(const LFMathExpression& node, LFMathStyle parentStyle, LFMathVariant variant) {
        const float size = m_baseSize * LFMathFont::styleScale(parentStyle);
        const LFMathStyle style = (parentStyle == LFMathStyle::Display || parentStyle == LFMathStyle::Text)
                ? LFMathStyle::Text : LFMathStyle::Script;
        size_t columns = 0;
        for (const auto& row : node.rows) columns = std::max(columns, row.size());
        if (columns == 0) return {};
        std::vector<std::vector<Box>> cells(node.rows.size());
        std::vector<float> columnWidths(columns, 0.0f);
        std::vector<float> rowAscents(node.rows.size(), 0.0f);
        std::vector<float> rowDescents(node.rows.size(), 0.0f);
        for (size_t r = 0; r < node.rows.size(); ++r) {
            cells[r].reserve(node.rows[r].size());
            for (size_t c = 0; c < node.rows[r].size(); ++c) {
                Box cell = layout(node.rows[r][c], style, variant);
                columnWidths[c] = std::max(columnWidths[c], cell.width);
                rowAscents[r] = std::max(rowAscents[r], cell.ascent);
                rowDescents[r] = std::max(rowDescents[r], cell.descent);
                cells[r].push_back(std::move(cell));
            }
        }
        const float columnGap = (node.text == "cases" ? 0.8f : 1.0f) * size;
        const float rowGap = (node.text == "smallmatrix" ? 0.18f : 0.30f) * size;
        float totalWidth = 0.0f;
        for (size_t c = 0; c < columns; ++c) totalWidth += columnWidths[c] + (c ? columnGap : 0.0f);
        float totalHeight = 0.0f;
        for (size_t r = 0; r < node.rows.size(); ++r) totalHeight += rowAscents[r] + rowDescents[r] + (r ? rowGap : 0.0f);
        const float axis = LFMathFont::kAxisRatio * size;
        float top = -axis - totalHeight * 0.5f;
        Box box;
        box.width = totalWidth;
        box.ascent = std::max(0.0f, -top);
        box.descent = std::max(0.0f, top + totalHeight);
        const bool leftAligned = node.text == "cases" || node.text == "aligned" || node.text == "gathered";
        for (size_t r = 0; r < node.rows.size(); ++r) {
            float rowBaseline = top + rowAscents[r];
            float x = 0.0f;
            for (size_t c = 0; c < columns; ++c) {
                if (c < cells[r].size()) {
                    const Box& cell = cells[r][c];
                    const bool alternateRight = node.text == "aligned" && (c % 2 == 0);
                    float offset = leftAligned ? (alternateRight ? columnWidths[c] - cell.width : 0.0f)
                                               : (columnWidths[c] - cell.width) * 0.5f;
                    appendBox(box, cell, x + std::max(0.0f, offset), rowBaseline);
                }
                x += columnWidths[c] + columnGap;
            }
            top += rowAscents[r] + rowDescents[r] + rowGap;
        }
        return box;
    }

    Box layoutText(const LFMathExpression& node, LFMathStyle style) {
        const float size = m_baseSize * LFMathFont::styleScale(style);
        float width = 0.0f;
        size_t offset = 0;
        while (offset < node.text.size()) {
            const uint32_t cp = decodeFirst(node.text, offset);
            if (cp == ' ') width += 0.32f * size;
            else if (cp >= 0x2E80) width += 1.0f * size;
            else width += 0.56f * size;
        }
        Box box;
        box.width = width;
        box.ascent = 0.82f * size;
        box.descent = 0.22f * size;
        LFMathItem item;
        item.type = LFMathItemType::Text;
        item.text = node.text;
        item.x = 0.0f;
        item.y = 0.0f;
        item.width = width;
        item.height = box.ascent + box.descent;
        item.fontSize = size;
        item.mathFont = false;
        box.items.push_back(std::move(item));
        return box;
    }
};

} // namespace

LFMathLayout LFMathLayoutBuilder::build(const LFMathExpressionPtr& root,
                                        const LFMathLayoutOptions& options) {
    LFMathLayout result;
    if (!root) return result;
    const float fontSize = std::isfinite(options.fontSize) ? std::max(1.0f, options.fontSize) : 16.0f;
    Builder builder(fontSize);
    Box box = builder.layout(root, options.style, LFMathVariant::Normal);
    result.width = std::max(0.0f, box.width);
    result.ascent = std::max(0.0f, box.ascent);
    result.descent = std::max(0.0f, box.descent);
    result.items = std::move(box.items);
    for (auto& item : result.items) {
        item.x = std::max(0.0f, item.x);
        item.y += result.ascent;
    }
    (void)options.maxWidth;
    return result;
}
