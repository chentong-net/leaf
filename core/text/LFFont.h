#ifndef LEAF_LFFONT_H
#define LEAF_LFFONT_H

/**
 * 内置字体的字重层级。
 * 自定义字体族仍可通过 LFText::setFontFamily 指定。
 */
enum class LFFontWeight {
    Regular,
    Medium,
    SemiBold,
    Bold
};

struct LFBundledFont {
    LFFontWeight weight;
    const char* fileName;
    const char* familyName;
};

inline constexpr const char* kLFDefaultFontFamily = "sans";
inline constexpr const char* kLFNotoSansSCFontFamily = "noto-sans-sc";
inline constexpr const char* kLFNotoSansSCMediumFontFamily = "noto-sans-sc-medium";
inline constexpr const char* kLFNotoSansSCSemiBoldFontFamily = "noto-sans-sc-semibold";
inline constexpr const char* kLFNotoSansSCBoldFontFamily = "noto-sans-sc-bold";
inline constexpr const char* kLFEmojiFontFamily = "emoji";
inline constexpr const char* kLFEmojiLightFontFamily = "emoji-light";
inline constexpr const char* kLFEmojiMediumFontFamily = "emoji-medium";
inline constexpr const char* kLFEmojiSemiBoldFontFamily = "emoji-semibold";
inline constexpr const char* kLFEmojiBoldFontFamily = "emoji-bold";

/** 数学字体族；作为独立内置字体加载，不加入普通正文的字体回退链。 */
inline constexpr const char* kLFMathFontFamily = "math";

inline constexpr LFBundledFont kLFBundledFonts[] = {
    {LFFontWeight::Regular, "Alibaba-PuHuiTi-Regular.ttf", "sans"},
    {LFFontWeight::Medium, "AlibabaPuHuiTi-3-65-Medium.ttf", "sans-medium"},
    {LFFontWeight::SemiBold, "AlibabaPuHuiTi-3-75-SemiBold.ttf", "sans-semibold"},
    {LFFontWeight::Bold, "AlibabaPuHuiTi-3-85-Bold.ttf", "sans-bold"},
    {LFFontWeight::Regular, "NotoSansSC-Regular.ttf", kLFNotoSansSCFontFamily},
    {LFFontWeight::Medium, "NotoSansSC-Medium.ttf", kLFNotoSansSCMediumFontFamily},
    {LFFontWeight::SemiBold, "NotoSansSC-SemiBold.ttf", kLFNotoSansSCSemiBoldFontFamily},
    {LFFontWeight::Bold, "NotoSansSC-Bold.ttf", kLFNotoSansSCBoldFontFamily},
    {LFFontWeight::Regular, "NotoEmoji-Regular.ttf", kLFEmojiFontFamily},
    {LFFontWeight::Regular, "NotoEmoji-Light.ttf", kLFEmojiLightFontFamily},
    {LFFontWeight::Medium, "NotoEmoji-Medium.ttf", kLFEmojiMediumFontFamily},
    {LFFontWeight::SemiBold, "NotoEmoji-SemiBold.ttf", kLFEmojiSemiBoldFontFamily},
    {LFFontWeight::Bold, "NotoEmoji-Bold.ttf", kLFEmojiBoldFontFamily},
    {LFFontWeight::Regular, "latinmodern-math.otf", kLFMathFontFamily}
};

class LFRenderer;

/**
 * 配置内置字体链。每条链按声明顺序查找字形。
 */
void configureLFBundledFontChains(LFRenderer& renderer);

inline constexpr const char* fontFamilyForWeight(LFFontWeight weight) noexcept {
    switch (weight) {
        case LFFontWeight::Medium:
            return "sans-medium";
        case LFFontWeight::SemiBold:
            return "sans-semibold";
        case LFFontWeight::Bold:
            return "sans-bold";
        case LFFontWeight::Regular:
        default:
            return kLFDefaultFontFamily;
    }
}

#endif // LEAF_LFFONT_H
