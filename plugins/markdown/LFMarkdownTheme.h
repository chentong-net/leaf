#ifndef LEAF_LFMARKDOWNTHEME_H
#define LEAF_LFMARKDOWNTHEME_H

#include "text/LFFont.h"

#include <array>
#include <cstdint>
#include <functional>
#include <string>

using LFMarkdownLinkCallback = std::function<void(const std::string&)>;

/**
 * Markdown 展示配置。
 *
 * 主题只描述颜色、字体和间距，不保存组件状态，也不参与语法解析。
 */
struct LFMarkdownTheme {
    uint32_t backgroundColor = 0xFFFFFFFF;
    uint32_t textColor = 0xFF1F2937;
    uint32_t boldTextColor = 0xFF0F172A;
    uint32_t italicTextColor = 0xFF374151;
    uint32_t headingColor = 0xFF111827;
    uint32_t linkColor = 0xFF2563EB;
    uint32_t codeTextColor = 0xFFE5E7EB;
    uint32_t inlineCodeTextColor = 0xFFBE123C;
    uint32_t inlineCodeBackgroundColor = 0xFFF3F4F6;
    uint32_t codeBlockBackgroundColor = 0xFF111827;
    uint32_t quoteBackgroundColor = 0xFFF8FAFC;
    uint32_t quoteBarColor = 0xFF60A5FA;
    uint32_t tableBorderColor = 0xFFE5E7EB;
    uint32_t tableHeaderBackgroundColor = 0xFFF3F4F6;
    uint32_t tableBodyBackgroundColor = 0xFFFFFFFF;
    uint32_t dividerColor = 0xFFD1D5DB;

    std::string fontFamily = kLFDefaultFontFamily;
    std::string codeFontFamily = kLFDefaultFontFamily;
    LFFontWeight boldWeight = LFFontWeight::Bold;

    std::array<float, 6> headingFontSizes = {30.0f, 24.0f, 20.0f, 18.0f, 16.0f, 15.0f};
    float bodyFontSize = 15.0f;
    float codeFontSize = 13.0f;
    float lineHeight = 1.55f;
    float contentPadding = 20.0f;
    float blockSpacing = 14.0f;
    float headingSpacing = 12.0f;
    float listMarkerWidth = 18.0f;
    float listMarkerGap = 6.0f;
    float listItemSpacing = 10.0f;
    float quoteBarWidth = 4.0f;
    float quoteHorizontalPadding = 12.0f;
    float quoteVerticalPadding = 6.0f;
    float quoteBlockSpacing = 6.0f;
    float imageMaxWidth = 320.0f;
    float imageMaxHeight = 240.0f;
    float inlineImageWidth = 96.0f;
    float inlineImageHeight = 64.0f;
    float tableCellPadding = 9.0f;
    float tableCellMinHeight = 36.0f;
    float cjkPunctuationCompression = 0.2f;
};

#endif // LEAF_LFMARKDOWNTHEME_H
