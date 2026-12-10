#include "LFMarkdownInlineView.h"

#include "LFEngine.h"
#include "event/LFEvent.h"
#include "render/LFRenderer.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr float kInlineCodeHorizontalPadding = 8.0f;
constexpr float kInlineCodeVerticalPadding = 1.0f;
constexpr float kUnderlineHeight = 1.0f;

float sanitizeLineHeight(float lineHeight) {
    return std::isfinite(lineHeight) && lineHeight > 0.0f ? lineHeight : 1.0f;
}

float sanitizeEdge(float value) {
    return std::isfinite(value) ? std::max(0.0f, value) : 0.0f;
}

float snapToPixel(float value, float pixelRatio) {
    if (!std::isfinite(value) || !std::isfinite(pixelRatio) || pixelRatio <= 0.0f) {
        return value;
    }
    return std::round(value * pixelRatio) / pixelRatio;
}

float canonicalizeWidth(float width, float pixelRatio) {
    if (!std::isfinite(width)) {
        return width;
    }
    return snapToPixel(std::max(0.0f, width), pixelRatio);
}

float reserveOneDevicePixel(float value, float pixelRatio) {
    if (!std::isfinite(value) || !std::isfinite(pixelRatio) || pixelRatio <= 0.0f) {
        return value;
    }
    return std::ceil((std::max(0.0f, value) + 1.0f / pixelRatio) * pixelRatio) /
           pixelRatio;
}

float ceilToDevicePixel(float value, float pixelRatio) {
    if (!std::isfinite(value) || !std::isfinite(pixelRatio) || pixelRatio <= 0.0f) {
        return value;
    }
    return std::ceil(std::max(0.0f, value) * pixelRatio) / pixelRatio;
}

} // namespace

bool LFMarkdownInlineView::Style::operator==(const Style& other) const {
    return bold == other.bold &&
           italic == other.italic &&
           code == other.code &&
           link == other.link &&
           destination == other.destination;
}

LFMarkdownInlineView::Ptr LFMarkdownInlineView::create(
        const std::vector<LFMarkdownInline>& inlines,
        const std::string& fontFamily,
        const std::string& codeFontFamily,
        LFFontWeight boldWeight,
        float fontSize,
        float lineHeight,
        uint32_t textColor,
        uint32_t boldTextColor,
        uint32_t italicTextColor,
        uint32_t linkColor,
        uint32_t inlineCodeTextColor,
        uint32_t inlineCodeBackgroundColor,
        LFMarkdownTextAlign align,
        LinkCallback onLinkTap) {
    auto view = std::shared_ptr<LFMarkdownInlineView>(
        new LFMarkdownInlineView(
            fontFamily,
            codeFontFamily,
            boldWeight,
            fontSize,
            lineHeight,
            textColor,
            boldTextColor,
            italicTextColor,
            linkColor,
            inlineCodeTextColor,
            inlineCodeBackgroundColor,
            align
        )
    );
    view->matchParentWidth();
    view->wrapContentHeight();
    view->appendInlines(inlines, Style{});
    view->installLinkHandler(std::move(onLinkTap));
    return view;
}

LFMarkdownInlineView::LFMarkdownInlineView(
        const std::string& fontFamily,
        const std::string& codeFontFamily,
        LFFontWeight boldWeight,
        float fontSize,
        float lineHeight,
        uint32_t textColor,
        uint32_t boldTextColor,
        uint32_t italicTextColor,
        uint32_t linkColor,
        uint32_t inlineCodeTextColor,
        uint32_t inlineCodeBackgroundColor,
        LFMarkdownTextAlign align)
    : m_fontFamily(fontFamily)
    , m_codeFontFamily(codeFontFamily)
    , m_boldWeight(boldWeight)
    , m_fontSize(std::max(1.0f, fontSize))
    , m_lineHeight(sanitizeLineHeight(lineHeight))
    , m_textColor(textColor)
    , m_boldTextColor(boldTextColor)
    , m_italicTextColor(italicTextColor)
    , m_linkColor(linkColor)
    , m_inlineCodeTextColor(inlineCodeTextColor)
    , m_inlineCodeBackgroundColor(inlineCodeBackgroundColor)
    , m_align(align) {
    setLayoutMeasureFunction(
        [this](const LFMeasureInput& input) {
            return measureLayout(input);
        }
    );
    setLayoutBaselineFunction(
        [this](const LFBaselineInput& input) {
            return baselineLayout(input);
        }
    );
}

void LFMarkdownInlineView::appendInlines(
        const std::vector<LFMarkdownInline>& inlines,
        const Style& style) {
    for (const LFMarkdownInline& value : inlines) {
        Style childStyle = style;
        const std::string* text = nullptr;
        switch (value.type) {
            case LFMarkdownInlineType::Text:
                text = &value.text;
                break;
            case LFMarkdownInlineType::Bold:
                childStyle.bold = true;
                appendInlines(value.children, childStyle);
                continue;
            case LFMarkdownInlineType::Italic:
                childStyle.italic = true;
                appendInlines(value.children, childStyle);
                continue;
            case LFMarkdownInlineType::Code:
                childStyle.code = true;
                text = &value.text;
                break;
            case LFMarkdownInlineType::Link:
                childStyle.link = true;
                childStyle.destination = value.destination;
                appendInlines(value.children, childStyle);
                continue;
            case LFMarkdownInlineType::Image:
                continue;
        }

        if (!text || text->empty()) continue;
        const size_t begin = m_text.size();
        m_text += *text;
        const size_t end = m_text.size();
        if (!m_runs.empty() && m_runs.back().style == childStyle &&
            m_runs.back().end == begin) {
            m_runs.back().end = end;
        } else {
            m_runs.push_back({begin, end, std::move(childStyle)});
        }
    }
}

void LFMarkdownInlineView::installLinkHandler(LinkCallback onLinkTap) {
    if (!onLinkTap) return;

    setOnTap(
        [this, callback = std::move(onLinkTap)](const LFPoint& point) {
            for (auto it = m_linkRegions.rbegin(); it != m_linkRegions.rend(); ++it) {
                const LFDrawRect& rect = it->rect;
                if (point.x >= rect.x && point.x <= rect.x + rect.width &&
                    point.y >= rect.y && point.y <= rect.y + rect.height) {
                    callback(it->destination);
                    return;
                }
            }
        }
    );
}

LFFontHandle LFMarkdownInlineView::resolveFont(
        LFRenderer* renderer,
        const Style& style) const {
    if (!renderer) return 0;
    std::string family = style.code ? m_codeFontFamily : m_fontFamily;
    if (!style.code &&
        style.bold &&
        family == kLFDefaultFontFamily) {
        family = fontFamilyForWeight(m_boldWeight);
    }
    LFFontHandle font = renderer->findFont(family);
    if (font == 0) {
        font = renderer->findFont("sans");
    }
    return font;
}

uint32_t LFMarkdownInlineView::colorForStyle(const Style& style) const {
    if (style.link) return m_linkColor;
    if (style.code) return m_inlineCodeTextColor;
    if (style.bold) return m_boldTextColor;
    if (style.italic) return m_italicTextColor;
    return m_textColor;
}

LFTextLineMetrics LFMarkdownInlineView::measureRange(
        LFRenderer* renderer,
        std::string_view range) const {
    LFTextLineMetrics result;
    if (!renderer || range.empty() || m_text.empty()) {
        return result;
    }

    const auto offset = static_cast<size_t>(range.data() - m_text.data());
    const size_t end = std::min(m_text.size(), offset + range.size());
    float cursorX = 0.0f;
    bool hasInk = false;

    for (const Run& run : m_runs) {
        if (run.end <= offset || run.begin >= end) continue;
        const size_t begin = std::max(offset, run.begin);
        const size_t fragmentEnd = std::min(end, run.end);
        const std::string_view fragment(
            m_text.data() + begin,
            fragmentEnd - begin
        );
        if (fragment.empty()) continue;

        const LFFontHandle font = resolveFont(renderer, run.style);
        if (font == 0) continue;
        const float fontSize = run.style.code
                ? std::max(1.0f, m_fontSize * 0.92f)
                : m_fontSize;
        const LFTextBounds bounds = renderer->measureTextInkBounds(
            font,
            fontSize,
            m_lineHeight,
            fragment
        );
        const float leadingSpace = run.style.code
                ? kInlineCodeHorizontalPadding * 0.5f
                : 0.0f;
        const float trailingSpace = run.style.code
                ? kInlineCodeHorizontalPadding * 0.5f
                : 0.0f;
        result.inkMinX = hasInk
                ? std::min(result.inkMinX, cursorX + leadingSpace + bounds.minX)
                : cursorX + leadingSpace + bounds.minX;
        result.inkMaxX = hasInk
                ? std::max(result.inkMaxX, cursorX + leadingSpace + bounds.maxX)
                : cursorX + leadingSpace + bounds.maxX;
        result.inkMinY = hasInk
                ? std::min(result.inkMinY, bounds.minY)
                : bounds.minY;
        result.inkMaxY = hasInk
                ? std::max(result.inkMaxY, bounds.maxY)
                : bounds.maxY;
        hasInk = true;
        cursorX += leadingSpace + std::max(0.0f, bounds.advance) + trailingSpace;
    }

    result.advance = cursorX;
    return result;
}

std::shared_ptr<const LFTextLayout> LFMarkdownInlineView::resolveLayout(
        LFRenderer* renderer,
        float wrapWidth) const {
    if (!renderer || m_text.empty()) {
        return nullptr;
    }

    const float pixelRatio = std::max(
        0.01f,
        LFEngine::getInstance().getPixelRatio()
    );
    const float effectiveWrapWidth = canonicalizeWidth(wrapWidth, pixelRatio);
    for (const CachedLayout& cached : m_layoutCache) {
        if (cached.layout &&
            cached.renderer == renderer &&
            cached.wrapWidth == effectiveWrapWidth &&
            cached.pixelRatio == pixelRatio) {
            return cached.layout;
        }
    }

    float naturalLineHeight = 0.0f;
    float firstBaseline = 0.0f;
    for (const Run& run : m_runs) {
        const LFFontHandle font = resolveFont(renderer, run.style);
        if (font == 0) continue;
        const float fontSize = run.style.code
                ? std::max(1.0f, m_fontSize * 0.92f)
                : m_fontSize;
        const LFFontMetrics metrics = renderer->measureFontMetrics(
            font,
            fontSize,
            m_lineHeight
        );
        naturalLineHeight = std::max(naturalLineHeight, metrics.lineHeight);
        firstBaseline = std::max(firstBaseline, metrics.ascender);
    }
    if (!std::isfinite(naturalLineHeight) || naturalLineHeight <= 0.0f) {
        naturalLineHeight = m_fontSize;
    }
    if (!std::isfinite(firstBaseline) || firstBaseline <= 0.0f) {
        firstBaseline = naturalLineHeight;
    }

    LFTextLayoutOptions options;
    options.wrapWidth = effectiveWrapWidth;
    options.lineAdvance = std::max(1.0f, naturalLineHeight * m_lineHeight);
    options.naturalLineHeight = naturalLineHeight;
    options.firstBaseline = firstBaseline;

    auto layout = std::make_shared<LFTextLayout>(
        LFTextLayoutBuilder::build(
            m_text,
            options,
            [this, renderer](std::string_view range) {
                return measureRange(renderer, range);
            }
        )
    );
    CachedLayout& slot =
            m_layoutCache[m_nextLayoutCacheSlot % m_layoutCache.size()];
    ++m_nextLayoutCacheSlot;
    slot.layout = layout;
    slot.renderer = renderer;
    slot.wrapWidth = effectiveWrapWidth;
    slot.pixelRatio = pixelRatio;
    return layout;
}

LFSize LFMarkdownInlineView::measureLayout(const LFMeasureInput& input) const {
    LFRenderer* renderer = LFEngine::getInstance().getRenderer();
    if (!renderer || m_text.empty()) {
        return {};
    }

    float wrapWidth = std::numeric_limits<float>::infinity();
    if (input.width.mode == LFMeasureMode::Exactly ||
        input.width.mode == LFMeasureMode::AtMost) {
        wrapWidth = std::max(0.0f, input.width.size);
    }
    const auto layout = resolveLayout(renderer, wrapWidth);
    if (!layout) {
        return {};
    }

    const float pixelRatio = std::max(
        0.01f,
        LFEngine::getInstance().getPixelRatio()
    );
    LFSize result{layout->width, layout->height};
    if (input.width.mode == LFMeasureMode::Exactly) {
        result.width = input.width.size;
    } else {
        const float naturalWidth = reserveOneDevicePixel(
            layout->width,
            pixelRatio
        );
        result.width = input.width.mode == LFMeasureMode::AtMost
                ? std::min(input.width.size, naturalWidth)
                : naturalWidth;
    }
    result.height = ceilToDevicePixel(layout->height, pixelRatio);
    return result;
}

float LFMarkdownInlineView::baselineLayout(const LFBaselineInput& input) const {
    if (m_text.empty()) {
        return std::max(0.0f, input.height);
    }

    const float contentX =
            sanitizeEdge(input.padding.left) + sanitizeEdge(input.border.left);
    const float contentY =
            sanitizeEdge(input.padding.top) + sanitizeEdge(input.border.top);
    const float contentWidth = std::max(
        0.0f,
        input.width - contentX -
            sanitizeEdge(input.padding.right) -
            sanitizeEdge(input.border.right)
    );
    const auto layout = resolveLayout(
        LFEngine::getInstance().getRenderer(),
        contentWidth
    );
    if (!layout || layout->empty()) {
        return std::max(0.0f, input.height);
    }
    return contentY + layout->firstBaseline;
}

void LFMarkdownInlineView::onDrawContent(LFPaint& paint) {
    LFRenderer* renderer = LFEngine::getInstance().getRenderer();
    if (!renderer || m_text.empty() || m_runs.empty()) {
        return;
    }

    const LFLayoutFrame& frame = getLayoutFrame();
    const float contentX =
            sanitizeEdge(frame.padding.left) + sanitizeEdge(frame.border.left);
    const float contentY =
            sanitizeEdge(frame.padding.top) + sanitizeEdge(frame.border.top);
    const float contentWidth = std::max(
        0.0f,
        getLayoutWidth() - contentX -
            sanitizeEdge(frame.padding.right) -
            sanitizeEdge(frame.border.right)
    );
    const auto layout = resolveLayout(renderer, contentWidth);
    if (!layout || layout->empty()) {
        return;
    }

    const float pixelRatio = std::max(
        0.01f,
        LFEngine::getInstance().getPixelRatio()
    );
    const LFTextLayoutAlign align =
            m_align == LFMarkdownTextAlign::Center
            ? LFTextLayoutAlign::Center
            : (m_align == LFMarkdownTextAlign::Right
                ? LFTextLayoutAlign::Right
                : LFTextLayoutAlign::Left);

    m_linkRegions.clear();
    for (size_t lineIndex = 0; lineIndex < layout->lines.size(); ++lineIndex) {
        const LFTextLine& line = layout->lines[lineIndex];
        if (line.begin >= line.end) continue;

        const float lineTop = contentY +
                static_cast<float>(lineIndex) * layout->lineAdvance;
        const float baseline = lineTop + layout->firstBaseline;
        float cursorX = snapToPixel(
            line.resolveOriginX(contentX, contentWidth, align),
            pixelRatio
        );

        for (const Run& run : m_runs) {
            if (run.end <= line.begin || run.begin >= line.end) continue;
            const size_t begin = std::max(line.begin, run.begin);
            const size_t end = std::min(line.end, run.end);
            const std::string_view fragment(
                m_text.data() + begin,
                end - begin
            );
            if (fragment.empty()) continue;

            const LFFontHandle font = resolveFont(renderer, run.style);
            if (font == 0) continue;
            const float fontSize = run.style.code
                    ? std::max(1.0f, m_fontSize * 0.92f)
                    : m_fontSize;
            const LFTextBounds bounds = renderer->measureTextInkBounds(
                font,
                fontSize,
                m_lineHeight,
                fragment
            );
            const float leadingSpace = run.style.code
                    ? kInlineCodeHorizontalPadding * 0.5f
                    : 0.0f;
            const float trailingSpace = run.style.code
                    ? kInlineCodeHorizontalPadding * 0.5f
                    : 0.0f;
            const float fragmentX = cursorX + leadingSpace;
            const float fragmentWidth = std::max(0.0f, bounds.advance);

            if (run.style.code) {
                const LFFontMetrics metrics = renderer->measureFontMetrics(
                    font,
                    fontSize,
                    m_lineHeight
                );
                const float ascender =
                    std::isfinite(metrics.ascender) && metrics.ascender > 0.0f
                        ? metrics.ascender
                        : fontSize;
                const float descender =
                    std::isfinite(metrics.descender) && metrics.descender <= 0.0f
                        ? metrics.descender
                        : 0.0f;
                paint.drawRoundedRect(
                    {
                        cursorX,
                        baseline - ascender - kInlineCodeVerticalPadding,
                        fragmentWidth + kInlineCodeHorizontalPadding,
                        std::max(
                            0.0f,
                            ascender - descender +
                                kInlineCodeVerticalPadding * 2.0f
                        )
                    },
                    3.0f,
                    m_inlineCodeBackgroundColor
                );
            }

            LFTextDraw draw;
            draw.font = font;
            draw.text = fragment;
            draw.x = fragmentX;
            draw.y = baseline;
            draw.visualBounds = {
                fragmentX - 1.0f,
                lineTop,
                fragmentWidth + 2.0f,
                std::max(m_fontSize * 1.5f, layout->lineAdvance)
            };
            draw.fontSize = fontSize;
            draw.lineHeight = m_lineHeight;
            draw.color = colorForStyle(run.style);
            draw.origin = LFTextOrigin::Baseline;
            draw.italic = run.style.italic;
            paint.drawText(draw);

            if (run.style.link) {
                if (isHovered()) {
                    const float underlineY =
                            baseline + std::max(1.0f, fontSize * 0.08f);
                    paint.drawLine(
                        fragmentX,
                        underlineY,
                        fragmentX + fragmentWidth,
                        underlineY,
                        colorForStyle(run.style),
                        std::max(1.0f, kUnderlineHeight / pixelRatio)
                    );
                }
                m_linkRegions.push_back({
                    {
                        fragmentX,
                        lineTop,
                        fragmentWidth,
                        layout->lineAdvance
                    },
                    run.style.destination
                });
            }

            cursorX += leadingSpace + fragmentWidth + trailingSpace;
        }
    }
}
