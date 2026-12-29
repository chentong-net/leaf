//
// Latin Modern Math 字体度量查询。
//

#ifndef LEAF_LFMATHFONT_H
#define LEAF_LFMATHFONT_H

#include "../model/LFMathModel.h"

#include <cstdint>
#include <string>

/** 单个数学字形的字体单位度量；坐标系为 y 轴向上，单位 1/1000 em。 */
struct LFMathGlyphMetrics {
    bool found = false;
    uint16_t advance = 600;
    int16_t xMin = 0;
    int16_t yMin = 0;
    int16_t xMax = 600;
    int16_t yMax = 700;
};

/**
 * 数学字体数据的只读查询入口。
 *
 * 度量来自随应用分发的 Latin Modern Math 1.959 字体，按码点静态存储，避免在
 * 每次公式排版时访问文件系统或依赖异步资源回调。本类不创建任何 Leaf 节点。
 */
class LFMathFont {
public:
    static LFMathGlyphMetrics metrics(uint32_t codepoint);
    static float advance(uint32_t codepoint, float fontSize);
    static float ascent(uint32_t codepoint, float fontSize);
    static float descent(uint32_t codepoint, float fontSize);

    /** 将基础字符映射为对应数学字母样式；无映射的码点原样返回。 */
    static uint32_t styledCodepoint(uint32_t codepoint, LFMathVariant variant);

    /** 按样式级别缩放字号。 */
    static float styleScale(LFMathStyle style);

    static std::string encodeUtf8(uint32_t codepoint);
    static bool hasGlyph(uint32_t codepoint);

    static constexpr float kUnitsPerEm = 1000.0f;
    static constexpr float kAxisRatio = 0.250f;
    static constexpr float kScriptScale = 0.70f;
    static constexpr float kScriptScriptScale = 0.50f;
    static constexpr float kSubscriptShift = 0.247f;
    static constexpr float kSuperscriptShift = 0.363f;
    static constexpr float kCrampedSuperscriptShift = 0.289f;
    static constexpr float kSubSupGapMin = 0.160f;
    static constexpr float kSuperscriptBottomMin = 0.108f;
    static constexpr float kSuperscriptBaselineDropMax = 0.250f;
    static constexpr float kSubscriptBaselineDropMin = 0.200f;
    static constexpr float kFractionRuleRatio = 0.040f;
    static constexpr float kFractionNumeratorShift = 0.394f;
    static constexpr float kFractionDenominatorShift = 0.345f;
    static constexpr float kFractionDisplayNumeratorShift = 0.677f;
    static constexpr float kFractionDisplayDenominatorShift = 0.686f;
    static constexpr float kFractionGapMin = 0.040f;
    static constexpr float kFractionDisplayGapMin = 0.120f;
    static constexpr float kRadicalRuleRatio = 0.040f;
    static constexpr float kRadicalVerticalGap = 0.050f;
    static constexpr float kRadicalDisplayGap = 0.148f;
    static constexpr float kUpperLimitGapMin = 0.200f;
    static constexpr float kLowerLimitGapMin = 0.167f;
    static constexpr float kUpperLimitRiseMin = 0.111f;
    static constexpr float kLowerLimitDropMin = 0.600f;
    static constexpr float kAccentBaseHeight = 0.450f;
};

#endif // LEAF_LFMATHFONT_H
