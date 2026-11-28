#ifndef LEAF_LFMARKDOWNINLINEVIEW_H
#define LEAF_LFMARKDOWNINLINEVIEW_H

#include "LFMarkdownDocument.h"
#include "text/LFFont.h"
#include "text/LFTextLayout.h"
#include "view/base/LFNode.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

class LFRenderer;

class LFMarkdownInlineView final : public LFNode {
public:
    using Ptr = std::shared_ptr<LFMarkdownInlineView>;
    using LinkCallback = std::function<void(const std::string&)>;

    static Ptr create(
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
            LinkCallback onLinkTap);

protected:
    void onDrawContent(LFPaint& paint) override;

private:
    struct Style {
        bool bold = false;
        bool italic = false;
        bool code = false;
        bool link = false;
        std::string destination;

        bool operator==(const Style& other) const;
    };

    struct Run {
        size_t begin = 0;
        size_t end = 0;
        Style style;
    };

    struct CachedLayout {
        std::shared_ptr<const LFTextLayout> layout;
        LFRenderer* renderer = nullptr;
        float wrapWidth = 0.0f;
        float pixelRatio = 1.0f;
    };

    struct LinkRegion {
        LFDrawRect rect;
        std::string destination;
    };

    LFMarkdownInlineView(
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
            LFMarkdownTextAlign align);

    void appendInlines(
            const std::vector<LFMarkdownInline>& inlines,
            const Style& style);
    void installLinkHandler(LinkCallback onLinkTap);

    LFSize measureLayout(const LFMeasureInput& input) const;
    float baselineLayout(const LFBaselineInput& input) const;
    std::shared_ptr<const LFTextLayout> resolveLayout(
            LFRenderer* renderer,
            float wrapWidth) const;
    LFTextLineMetrics measureRange(
            LFRenderer* renderer,
            std::string_view range) const;
    LFFontHandle resolveFont(LFRenderer* renderer, const Style& style) const;
    uint32_t colorForStyle(const Style& style) const;

    std::string m_text;
    std::vector<Run> m_runs;
    std::string m_fontFamily;
    std::string m_codeFontFamily;
    LFFontWeight m_boldWeight = LFFontWeight::Bold;
    float m_fontSize = 14.0f;
    float m_lineHeight = 1.5f;
    uint32_t m_textColor = 0xFF000000;
    uint32_t m_boldTextColor = 0xFF000000;
    uint32_t m_italicTextColor = 0xFF000000;
    uint32_t m_linkColor = 0xFF2563EB;
    uint32_t m_inlineCodeTextColor = 0xFF000000;
    uint32_t m_inlineCodeBackgroundColor = 0xFFF3F4F6;
    LFMarkdownTextAlign m_align = LFMarkdownTextAlign::Left;
    mutable size_t m_nextLayoutCacheSlot = 0;
    mutable std::array<CachedLayout, 4> m_layoutCache;
    std::vector<LinkRegion> m_linkRegions;
};

#endif // LEAF_LFMARKDOWNINLINEVIEW_H
