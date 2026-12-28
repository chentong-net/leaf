#include "view/base/LFRichText.h"

#include "LFEngine.h"
#include "text/LFTextLayout.h"
#include "text/LFTextWrap.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace {

constexpr float kMinimumFontSize = 1.0f;
constexpr float kDefaultFontSize = 16.0f;
constexpr float kMinimumDevicePixel = 1.0f;
constexpr float kUnderlineScale = 0.08f;

float sanitizeLineHeight(float lineHeight) {
    return std::isfinite(lineHeight) && lineHeight > 0.0f
            ? lineHeight
            : 1.0f;
}

float sanitizeFontSize(float fontSize) {
    if (!std::isfinite(fontSize)) {
        return kDefaultFontSize;
    }
    return std::max(kMinimumFontSize, fontSize);
}

float sanitizeNonNegative(float value) {
    return std::isfinite(value) ? std::max(0.0f, value) : 0.0f;
}

float sanitizeEdge(float value) {
    return std::isfinite(value) ? std::max(0.0f, value) : 0.0f;
}

float sanitizeAdvance(float value) {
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

struct ContentBox {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

ContentBox resolveContentBox(const LFEdgeInsets& padding,
                             const LFEdgeInsets& border,
                             float width,
                             float height) {
    ContentBox content;
    content.x = sanitizeEdge(padding.left) + sanitizeEdge(border.left);
    content.y = sanitizeEdge(padding.top) + sanitizeEdge(border.top);
    content.width = std::max(
        0.0f,
        width - content.x -
            sanitizeEdge(padding.right) - sanitizeEdge(border.right)
    );
    content.height = std::max(
        0.0f,
        height - content.y -
            sanitizeEdge(padding.bottom) - sanitizeEdge(border.bottom)
    );
    return content;
}

bool hasVisibleBackground(const LFRichTextStyle& style) {
    return (style.backgroundColor >> 24) != 0;
}

std::string effectiveFontFamily(const LFRichTextStyle& style) {
    const std::string& family = style.fontFamily.empty()
            ? std::string(kLFDefaultFontFamily)
            : style.fontFamily;
    if (family == kLFDefaultFontFamily &&
        style.fontWeight != LFFontWeight::Regular) {
        return fontFamilyForWeight(style.fontWeight);
    }
    return family;
}

LFRichTextStyle sanitizeStyle(LFRichTextStyle style) {
    style.fontFamily = effectiveFontFamily(style);
    style.fontSize = sanitizeFontSize(style.fontSize);
    style.backgroundPaddingX = sanitizeNonNegative(style.backgroundPaddingX);
    style.backgroundPaddingY = sanitizeNonNegative(style.backgroundPaddingY);
    style.backgroundCornerRadius = sanitizeNonNegative(style.backgroundCornerRadius);
    if (!hasVisibleBackground(style)) {
        style.backgroundPaddingX = 0.0f;
        style.backgroundPaddingY = 0.0f;
        style.backgroundCornerRadius = 0.0f;
    }
    return style;
}

} // namespace

bool LFRichTextStyle::operator==(const LFRichTextStyle& other) const {
    return fontFamily == other.fontFamily &&
           fontSize == other.fontSize &&
           fontWeight == other.fontWeight &&
           textColor == other.textColor &&
           italic == other.italic &&
           underline == other.underline &&
           hoverUnderline == other.hoverUnderline &&
           backgroundColor == other.backgroundColor &&
           backgroundPaddingX == other.backgroundPaddingX &&
           backgroundPaddingY == other.backgroundPaddingY &&
           backgroundCornerRadius == other.backgroundCornerRadius;
}

bool LFRichTextStyle::operator!=(const LFRichTextStyle& other) const {
    return !(*this == other);
}

bool LFRichTextRun::operator==(const LFRichTextRun& other) const {
    return text == other.text && style == other.style && action == other.action;
}

bool LFRichTextRun::operator!=(const LFRichTextRun& other) const {
    return !(*this == other);
}

LFRichText::Ptr LFRichText::create() {
    return std::make_shared<LFRichText>();
}

LFRichText::Ptr LFRichText::create(std::vector<LFRichTextRun> runs) {
    auto view = std::make_shared<LFRichText>();
    view->setRuns(std::move(runs));
    return view;
}

LFRichText::LFRichText() {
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
    setOnTap(
        [this](const LFPoint& point) {
            dispatchAction(point);
        }
    );
}

void LFRichText::setRuns(std::vector<LFRichTextRun> runs) {
    replaceRuns(std::move(runs));
}

void LFRichText::replaceRuns(std::vector<LFRichTextRun> input) {
    std::vector<LFRichTextRun> normalized;
    normalized.reserve(input.size());

    for (LFRichTextRun& run : input) {
        if (run.text.empty()) {
            continue;
        }
        run.style = sanitizeStyle(std::move(run.style));
        if (!normalized.empty() && normalized.back() == run) {
            normalized.back().text += run.text;
            continue;
        }
        normalized.push_back(std::move(run));
    }

    if (normalized == m_runs) {
        return;
    }

    m_runs = std::move(normalized);
    m_text.clear();
    m_runRanges.clear();
    m_runRanges.reserve(m_runs.size());
    size_t totalBytes = 0;
    for (const LFRichTextRun& run : m_runs) {
        totalBytes += run.text.size();
    }
    m_text.reserve(totalBytes);
    for (const LFRichTextRun& run : m_runs) {
        const size_t begin = m_text.size();
        m_text += run.text;
        m_runRanges.push_back({begin, m_text.size()});
    }

    invalidateRichLayoutCache();
    invalidateLayout();
}

void LFRichText::setLineHeight(float lineHeight) {
    const float safeLineHeight = sanitizeLineHeight(lineHeight);
    if (m_lineHeight == safeLineHeight) {
        return;
    }
    m_lineHeight = safeLineHeight;
    invalidateRichLayoutCache();
    invalidateLayout();
}

void LFRichText::setTextHAlign(LFTextHAlign align) {
    if (m_textHAlign == align) {
        return;
    }
    m_textHAlign = align;
    markDirty();
}

void LFRichText::setTextVAlign(LFTextVAlign align) {
    if (m_textVAlign == align) {
        return;
    }
    m_textVAlign = align;
    invalidateLayout();
}

void LFRichText::setOnAction(ActionCallback callback) {
    m_onAction = std::move(callback);
}

void LFRichText::setWrapRules(std::shared_ptr<const LFTextWrap> rules) {
    if (!m_wrapRules && !rules) return;
    m_wrapRules = std::move(rules);
    invalidateRichLayoutCache();
    invalidateLayout();
}

void LFRichText::invalidateRichLayoutCache() {
    ++m_layoutGeneration;
    m_actionRegions.clear();
}

void LFRichText::onHoverChanged(bool hovered) {
    (void) hovered;
    markDirty();
}

LFRenderer* LFRichText::measureContext() const {
    return LFEngine::getInstance().getRenderer();
}

LFRichText::ResolvedStyle LFRichText::resolveStyle(
        LFRenderer* renderer,
        const LFRichTextStyle& style) const {
    ResolvedStyle resolved;
    if (!renderer) {
        return resolved;
    }

    resolved.font = renderer->findFont(effectiveFontFamily(style));
    if (resolved.font == 0) {
        resolved.font = renderer->findFont(kLFDefaultFontFamily);
    }
    resolved.fontSize = sanitizeFontSize(style.fontSize);
    if (hasVisibleBackground(style)) {
        resolved.backgroundPaddingX = sanitizeNonNegative(style.backgroundPaddingX);
        resolved.backgroundPaddingY = sanitizeNonNegative(style.backgroundPaddingY);
        resolved.backgroundCornerRadius = sanitizeNonNegative(
            style.backgroundCornerRadius
        );
    }
    return resolved;
}

LFTextLineMetrics LFRichText::measureRange(
        LFRenderer* renderer,
        size_t rangeBegin,
        size_t rangeEnd,
        float virtualBaseline) const {
    LFTextLineMetrics result;
    if (!renderer || rangeBegin >= rangeEnd || rangeEnd > m_text.size()) {
        return result;
    }

    float cursorX = 0.0f;
    bool hasInk = false;
    for (size_t runIndex = 0; runIndex < m_runRanges.size(); ++runIndex) {
        const RunRange& range = m_runRanges[runIndex];
        if (range.end <= rangeBegin || range.begin >= rangeEnd) {
            continue;
        }

        const size_t begin = std::max(rangeBegin, range.begin);
        const size_t end = std::min(rangeEnd, range.end);
        if (begin >= end) {
            continue;
        }

        const LFRichTextRun& run = m_runs[runIndex];
        const ResolvedStyle style = resolveStyle(renderer, run.style);
        if (style.font == 0) {
            continue;
        }

        const std::string_view fragment(
            m_text.data() + begin,
            end - begin
        );
        const LFTextBounds bounds = renderer->measureTextInkBounds(
            style.font,
            style.fontSize,
            m_lineHeight,
            fragment
        );
        const LFFontMetrics metrics = renderer->measureFontMetrics(
            style.font,
            style.fontSize,
            m_lineHeight
        );
        float ascender = metrics.ascender;
        if (!std::isfinite(ascender) || ascender <= 0.0f) {
            ascender = style.fontSize;
        }
        const float textAdvance = sanitizeAdvance(bounds.advance);
        const float paddingX = style.backgroundPaddingX;
        const float paddingY = style.backgroundPaddingY;
        const float fragmentX = cursorX + paddingX;
        const float minX = fragmentX + bounds.minX;
        const float maxX = fragmentX + bounds.maxX;
        // 不同字体的 top-origin 墨迹边界具有不同基线。先减去各自 ascender
        // 转成真实基线相对坐标，再平移到布局器统一的虚拟基线，避免较小字体
        // 在混合字号段落中被按最大字体的基线错误放置。
        const float minY = bounds.minY - ascender + virtualBaseline - paddingY;
        const float maxY = bounds.maxY - ascender + virtualBaseline + paddingY;

        if (hasInk) {
            result.inkMinX = std::min(result.inkMinX, minX);
            result.inkMaxX = std::max(result.inkMaxX, maxX);
            result.inkMinY = std::min(result.inkMinY, minY);
            result.inkMaxY = std::max(result.inkMaxY, maxY);
        } else {
            result.inkMinX = minX;
            result.inkMaxX = maxX;
            result.inkMinY = minY;
            result.inkMaxY = maxY;
            hasInk = true;
        }
        cursorX += paddingX + textAdvance + paddingX;
    }

    if (hasInk) {
        result.advance = cursorX;
    }
    return result;
}

LFRichText::LineLayout LFRichText::buildLineLayout(
        LFRenderer* renderer,
        size_t rangeBegin,
        size_t rangeEnd) const {
    LineLayout line;
    line.begin = rangeBegin;
    line.end = rangeEnd;
    if (!renderer || rangeBegin >= rangeEnd || rangeEnd > m_text.size()) {
        return line;
    }

    float cursorX = 0.0f;
    bool hasInk = false;
    for (size_t runIndex = 0; runIndex < m_runRanges.size(); ++runIndex) {
        const RunRange& range = m_runRanges[runIndex];
        if (range.end <= rangeBegin || range.begin >= rangeEnd) {
            continue;
        }

        const size_t begin = std::max(rangeBegin, range.begin);
        const size_t end = std::min(rangeEnd, range.end);
        if (begin >= end) {
            continue;
        }

        const LFRichTextRun& run = m_runs[runIndex];
        const ResolvedStyle style = resolveStyle(renderer, run.style);
        if (style.font == 0) {
            continue;
        }

        const std::string_view fragment(
            m_text.data() + begin,
            end - begin
        );
        const LFTextBounds bounds = renderer->measureTextInkBounds(
            style.font,
            style.fontSize,
            m_lineHeight,
            fragment
        );
        const LFFontMetrics metrics = renderer->measureFontMetrics(
            style.font,
            style.fontSize,
            m_lineHeight
        );
        float ascender = metrics.ascender;
        if (!std::isfinite(ascender) || ascender <= 0.0f) {
            ascender = style.fontSize;
        }
        FragmentLayout fragmentLayout;
        fragmentLayout.begin = begin;
        fragmentLayout.end = end;
        fragmentLayout.runIndex = runIndex;
        fragmentLayout.x = cursorX;
        fragmentLayout.textX = cursorX + style.backgroundPaddingX;
        fragmentLayout.textAdvance = sanitizeAdvance(bounds.advance);
        fragmentLayout.advance = style.backgroundPaddingX +
                                 fragmentLayout.textAdvance +
                                 style.backgroundPaddingX;
        // measureTextInkBounds() 以字体顶部为锚点；绘制文字时以基线为锚点。
        // top-origin 基线位于 ascender 处，因此扣除 ascender 后得到相对基线的墨迹边界。
        fragmentLayout.inkMinY = bounds.minY - ascender;
        fragmentLayout.inkMaxY = bounds.maxY - ascender;
        fragmentLayout.font = style.font;
        fragmentLayout.style = style;

        const float minX = fragmentLayout.textX + bounds.minX;
        const float maxX = fragmentLayout.textX + bounds.maxX;
        const float minY = fragmentLayout.inkMinY - style.backgroundPaddingY;
        const float maxY = fragmentLayout.inkMaxY + style.backgroundPaddingY;
        if (hasInk) {
            line.inkMinX = std::min(line.inkMinX, minX);
            line.inkMaxX = std::max(line.inkMaxX, maxX);
            line.inkMinY = std::min(line.inkMinY, minY);
            line.inkMaxY = std::max(line.inkMaxY, maxY);
        } else {
            line.inkMinX = minX;
            line.inkMaxX = maxX;
            line.inkMinY = minY;
            line.inkMaxY = maxY;
            hasInk = true;
        }

        cursorX += fragmentLayout.advance;
        line.fragments.push_back(fragmentLayout);
    }

    line.advance = cursorX;
    return line;
}

std::shared_ptr<const LFRichText::Layout> LFRichText::buildLayout(
        LFRenderer* renderer,
        float wrapWidth) const {
    if (!renderer || m_text.empty()) {
        return nullptr;
    }

    float naturalLineHeight = 0.0f;
    float firstBaseline = 0.0f;
    for (const LFRichTextRun& run : m_runs) {
        const ResolvedStyle style = resolveStyle(renderer, run.style);
        if (style.font == 0) {
            continue;
        }
        const LFFontMetrics metrics = renderer->measureFontMetrics(
            style.font,
            style.fontSize,
            m_lineHeight
        );
        if (std::isfinite(metrics.lineHeight)) {
            naturalLineHeight = std::max(naturalLineHeight, metrics.lineHeight);
        }
        if (std::isfinite(metrics.ascender)) {
            firstBaseline = std::max(firstBaseline, metrics.ascender);
        }
    }
    if (!std::isfinite(naturalLineHeight) || naturalLineHeight <= 0.0f) {
        naturalLineHeight = std::max(kMinimumFontSize, m_runs.front().style.fontSize);
    }
    if (!std::isfinite(firstBaseline) || firstBaseline <= 0.0f) {
        firstBaseline = naturalLineHeight;
    }

    LFTextLayoutOptions options;
    options.wrapWidth = wrapWidth;
    options.lineAdvance = std::max(1.0f, naturalLineHeight * m_lineHeight);
    options.naturalLineHeight = naturalLineHeight;
    options.firstBaseline = firstBaseline;
    options.wrapRules = m_wrapRules;

    const LFTextLayout baseLayout = LFTextLayoutBuilder::build(
        m_text,
        options,
        [this, renderer, virtualBaseline = firstBaseline](std::string_view range) {
            if (range.data() < m_text.data() || range.data() > m_text.data() + m_text.size()) {
                return LFTextLineMetrics{};
            }
            const size_t begin = static_cast<size_t>(range.data() - m_text.data());
            const size_t end = std::min(m_text.size(), begin + range.size());
            return measureRange(renderer, begin, end, virtualBaseline);
        }
    );

    auto layout = std::make_shared<Layout>();
    layout->width = baseLayout.width;
    layout->height = baseLayout.height;
    layout->lineAdvance = baseLayout.lineAdvance;
    layout->firstBaseline = baseLayout.firstBaseline;
    layout->lines.reserve(baseLayout.lines.size());

    for (const LFTextLine& baseLine : baseLayout.lines) {
        LineLayout line = buildLineLayout(renderer, baseLine.begin, baseLine.end);
        if (line.fragments.empty()) {
            line.advance = baseLine.advance;
            line.inkMinX = baseLine.inkMinX;
            line.inkMaxX = baseLine.inkMaxX;
            line.inkMinY = baseLine.inkMinY;
            line.inkMaxY = baseLine.inkMaxY;
        }
        layout->lines.push_back(std::move(line));
    }

    return layout;
}

std::shared_ptr<const LFRichText::Layout> LFRichText::resolveLayout(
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
    const uint64_t wrapRulesRevision =
            m_wrapRules ? m_wrapRules->revision() : 0;

    for (const CachedLayout& cached : m_layoutCache) {
        if (cached.layout &&
            cached.generation == m_layoutGeneration &&
            cached.renderer == renderer &&
            cached.wrapWidth == effectiveWrapWidth &&
            cached.pixelRatio == pixelRatio &&
            cached.wrapRules == m_wrapRules.get() &&
            cached.wrapRulesRevision == wrapRulesRevision) {
            return cached.layout;
        }
    }

    auto layout = buildLayout(renderer, effectiveWrapWidth);
    if (!layout) {
        return nullptr;
    }

    CachedLayout& slot =
            m_layoutCache[m_nextLayoutCacheSlot % m_layoutCache.size()];
    ++m_nextLayoutCacheSlot;
    slot.layout = layout;
    slot.renderer = renderer;
    slot.wrapWidth = effectiveWrapWidth;
    slot.pixelRatio = pixelRatio;
    slot.wrapRules = m_wrapRules.get();
    slot.wrapRulesRevision = wrapRulesRevision;
    slot.generation = m_layoutGeneration;
    return layout;
}

LFSize LFRichText::measureLayout(const LFMeasureInput& input) const {
    LFRenderer* renderer = measureContext();
    if (!renderer || m_text.empty()) {
        return {};
    }

    float wrapWidth = std::numeric_limits<float>::infinity();
    if (input.width.mode == LFMeasureMode::Exactly ||
        input.width.mode == LFMeasureMode::AtMost) {
        wrapWidth = std::max(0.0f, input.width.size);
    }

    const auto layout = resolveLayout(renderer, wrapWidth);
    if (!layout || layout->empty()) {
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

float LFRichText::baselineLayout(const LFBaselineInput& input) const {
    if (m_text.empty()) {
        return std::max(0.0f, input.height);
    }

    const ContentBox content = resolveContentBox(
        input.padding,
        input.border,
        input.width,
        input.height
    );
    const auto layout = resolveLayout(measureContext(), content.width);
    if (!layout || layout->empty()) {
        return std::max(0.0f, input.height);
    }

    float drawY = content.y;
    switch (m_textVAlign) {
        case LFTextVAlign::Center:
            drawY += (content.height - layout->height) * 0.5f;
            break;
        case LFTextVAlign::Bottom:
            drawY += content.height - layout->height;
            break;
        case LFTextVAlign::Top:
        default:
            break;
    }
    return drawY + layout->firstBaseline;
}

void LFRichText::onDrawContent(LFPaint& paint) {
    m_actionRegions.clear();

    LFRenderer* renderer = LFEngine::getInstance().getRenderer();
    if (!renderer || m_text.empty() || m_runs.empty()) {
        return;
    }

    const LFLayoutFrame& frame = getLayoutFrame();
    const ContentBox content = resolveContentBox(
        frame.padding,
        frame.border,
        getLayoutWidth(),
        getLayoutHeight()
    );
    if (content.width <= 0.0f || content.height <= 0.0f) {
        return;
    }

    const auto layout = resolveLayout(renderer, content.width);
    if (!layout || layout->empty()) {
        return;
    }

    float drawY = content.y;
    switch (m_textVAlign) {
        case LFTextVAlign::Center:
            drawY += (content.height - layout->height) * 0.5f;
            break;
        case LFTextVAlign::Bottom:
            drawY += content.height - layout->height;
            break;
        case LFTextVAlign::Top:
        default:
            break;
    }

    const float pixelRatio = std::max(
        0.01f,
        LFEngine::getInstance().getPixelRatio()
    );
    const float underlineThickness = std::max(
        1.0f,
        kMinimumDevicePixel / pixelRatio
    );

    for (size_t lineIndex = 0; lineIndex < layout->lines.size(); ++lineIndex) {
        const LineLayout& line = layout->lines[lineIndex];
        if (line.begin >= line.end || line.end > m_text.size()) {
            continue;
        }

        const float lineTop = drawY +
                static_cast<float>(lineIndex) * layout->lineAdvance;
        const float baseline = lineTop + layout->firstBaseline;
        const float originX = snapToPixel(
            [&]() {
                switch (m_textHAlign) {
                    case LFTextHAlign::Center: {
                        const float inkWidth = line.inkMaxX - line.inkMinX;
                        if (inkWidth > 0.0f) {
                            return content.x + content.width * 0.5f -
                                   (line.inkMinX + line.inkMaxX) * 0.5f;
                        }
                        return content.x + (content.width - line.advance) * 0.5f;
                    }
                    case LFTextHAlign::Right:
                        return content.x + content.width - line.advance;
                    case LFTextHAlign::Left:
                    default:
                        return content.x;
                }
            }(),
            pixelRatio
        );

        // 背景先于整行文字绘制，避免后一个片段的背景覆盖前一个斜体字形的悬出部分。
        for (const FragmentLayout& fragment : line.fragments) {
            const LFRichTextStyle& style = m_runs[fragment.runIndex].style;
            if (!hasVisibleBackground(style) || fragment.advance <= 0.0f) {
                continue;
            }
            const float backgroundX = originX + fragment.x;
            // 字形墨迹并不填满字体度量中的全部上伸与下伸区域。以实际墨迹为基准
            // 对称扩展背景，才能在纯中文、无下伸字母和含下伸字母的片段间保持视觉居中。
            const float backgroundTop = baseline + fragment.inkMinY -
                    fragment.style.backgroundPaddingY;
            const float backgroundHeight =
                    fragment.inkMaxY - fragment.inkMinY +
                    fragment.style.backgroundPaddingY * 2.0f;
            if (backgroundHeight <= 0.0f) {
                continue;
            }
            const float radius = std::min(
                fragment.style.backgroundCornerRadius,
                std::min(fragment.advance, backgroundHeight) * 0.5f
            );
            paint.drawRoundedRect(
                {
                    backgroundX,
                    backgroundTop,
                    fragment.advance,
                    backgroundHeight
                },
                radius,
                style.backgroundColor
            );
        }

        for (const FragmentLayout& fragment : line.fragments) {
            if (fragment.begin >= fragment.end || fragment.end > m_text.size()) {
                continue;
            }
            const LFRichTextRun& run = m_runs[fragment.runIndex];
            const LFRichTextStyle& style = run.style;
            const float textX = originX + fragment.textX;

            LFTextDraw draw;
            draw.font = fragment.font;
            draw.text = std::string_view(m_text).substr(
                fragment.begin,
                fragment.end - fragment.begin
            );
            draw.x = textX;
            draw.y = baseline;
            const float horizontalPadding = style.italic
                    ? fragment.style.fontSize * 0.25f
                    : kMinimumDevicePixel;
            draw.visualBounds = {
                textX - horizontalPadding,
                lineTop,
                fragment.textAdvance + horizontalPadding * 2.0f,
                std::max(fragment.style.fontSize * 1.5f, layout->lineAdvance)
            };
            draw.fontSize = fragment.style.fontSize;
            draw.lineHeight = m_lineHeight;
            draw.color = style.textColor;
            draw.origin = LFTextOrigin::Baseline;
            draw.italic = style.italic;
            paint.drawText(draw);

            if (style.underline || (style.hoverUnderline && isHovered())) {
                const float underlineY = baseline +
                        std::max(1.0f, fragment.style.fontSize * kUnderlineScale);
                paint.drawRect(
                    {
                        textX,
                        underlineY,
                        fragment.textAdvance,
                        underlineThickness
                    },
                    style.textColor
                );
            }

            if (!run.action.empty()) {
                m_actionRegions.push_back({
                    {
                        originX + fragment.x,
                        lineTop,
                        fragment.advance,
                        layout->lineAdvance
                    },
                    run.action
                });
            }
        }
    }
}

void LFRichText::dispatchAction(const LFPoint& point) const {
    // 手势回调携带窗口坐标；绘制缓存的动作区域位于节点内容坐标系。
    float localX = 0.0f;
    float localY = 0.0f;
    if (!convertWindowPointToLocal(point.x, point.y, localX, localY)) {
        return;
    }

    for (auto it = m_actionRegions.rbegin(); it != m_actionRegions.rend(); ++it) {
        const LFDrawRect& rect = it->rect;
        if (localX < rect.x || localX > rect.x + rect.width ||
            localY < rect.y || localY > rect.y + rect.height) {
            continue;
        }
        if (m_onAction) {
            const std::string action = it->action;
            m_onAction(action);
        }
        return;
    }
}
