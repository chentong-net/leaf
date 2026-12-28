#ifndef LEAF_LFRICHTEXT_H
#define LEAF_LFRICHTEXT_H

#include "view/base/LFText.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

struct LFTextLineMetrics;
class LFTextWrap;

/**
 * 单个富文本片段的最终绘制样式。
 *
 * 样式由调用方完成语义解释，例如将 Markdown 粗体转换成字重、将行内代码转换成
 * 等宽字体和背景。LFRichText 不解析任何标记语言，只使用这里的最终值进行排版和
 * 绘制。fontSize 和背景内边距必须是有限值；非有限输入会在设置片段时被规范化。
 */
struct LFRichTextStyle {
    std::string fontFamily = kLFDefaultFontFamily;
    float fontSize = 16.0f;
    LFFontWeight fontWeight = LFFontWeight::Regular;
    uint32_t textColor = 0xFF000000;
    bool italic = false;
    bool underline = false;
    bool hoverUnderline = false;

    /** ARGB 背景色，alpha 为 0 时不绘制背景，背景内边距也不占用布局宽度。 */
    uint32_t backgroundColor = 0x00000000;
    float backgroundPaddingX = 0.0f;
    float backgroundPaddingY = 0.0f;
    float backgroundCornerRadius = 0.0f;

    bool operator==(const LFRichTextStyle& other) const;
    bool operator!=(const LFRichTextStyle& other) const;
};

/**
 * 一段连续文字及其最终样式。
 *
 * action 非空时，该片段成为可点击区域；点击后通过 LFRichText::setOnAction()
 * 设置的回调原样返回 action。action 只描述交互标识，不参与文字形状或布局。
 */
struct LFRichTextRun {
    std::string text;
    LFRichTextStyle style;
    std::string action;

    bool operator==(const LFRichTextRun& other) const;
    bool operator!=(const LFRichTextRun& other) const;
};

/**
 * 由多个不同样式片段组成的连续文字组件。
 *
 * LFRichText 与 LFText 都作为叶子节点参与父容器布局。LFText 处理单一样式文字；
 * LFRichText 处理一整段内部具有多种字体、字号、颜色、背景或动作的文字。相邻且
 * 最终样式相同的片段会在内部合并，整段文字使用同一个断行结果，不能退化为多个
 * 独立文字节点排列。
 *
 * 布局遵循以下约束：
 * - 行距以组件内最大字体度量为基准，保证同一段文字各行具有稳定的垂直节奏。
 * - 背景按最终行内片段绘制；跨行片段在每行分别形成背景，不产生覆盖多行的矩形。
 * - 文本和动作命中区域使用同一份缓存布局，父容器尺寸不变时绘制不会重新测量。
 * - 空片段不产生节点或命中区域；文本为空时组件测量为零尺寸。
 *
 * 实例状态由主线程维护。布局可缓存并由绘制阶段读取；setRuns() 以及其他影响
 * 几何的设置在提交后立即失效旧布局，下一次测量或绘制会生成完整的新布局。
 */
class LFRichText final : public LFNode {
public:
    using Ptr = std::shared_ptr<LFRichText>;
    using ActionCallback = std::function<void(const std::string&)>;

    static Ptr create();
    static Ptr create(std::vector<LFRichTextRun> runs);

    LFRichText();
    ~LFRichText() override = default;

    /**
     * 替换全部文字片段。
     *
     * 空文字片段被丢弃；相邻片段只有在完整样式和 action 均相同时才合并。输入被
     * 复制并规范化，调用方之后修改原 vector 不会影响组件。
     */
    void setRuns(std::vector<LFRichTextRun> runs);
    const std::vector<LFRichTextRun>& getRuns() const { return m_runs; }

    /**
     * 设置全局行高倍数。
     *
     * 值必须为有限正数；非法值按 1.0 处理。该设置影响所有行，改变后会使缓存布局
     * 和 Yoga 尺寸失效。
     */
    void setLineHeight(float lineHeight);
    float getLineHeight() const { return m_lineHeight; }

    /** 设置各行在内容区域内的水平对齐方式；不影响测量宽度或片段顺序。 */
    void setTextHAlign(LFTextHAlign align);
    LFTextHAlign getTextHAlign() const { return m_textHAlign; }

    /** 设置布局高度大于文字实际高度时文字在内容区域内的垂直位置。 */
    void setTextVAlign(LFTextVAlign align);
    LFTextVAlign getTextVAlign() const { return m_textVAlign; }

    /**
     * 设置片段动作回调。
     *
     * 回调只由 action 非空片段的点击触发。替换或清空回调不需要重新测量；命中区域
     * 始终根据最近一次完整绘制结果确定。
     */
    void setOnAction(ActionCallback callback);

    /** 设置自动换行规则；nullptr 保持默认单词优先策略。 */
    void setWrapRules(std::shared_ptr<const LFTextWrap> rules);
    const std::shared_ptr<const LFTextWrap>& getWrapRules() const {
        return m_wrapRules;
    }

protected:
    void onDrawContent(LFPaint& paint) override;
    void onHoverChanged(bool hovered) override;

private:
    struct ResolvedStyle {
        LFFontHandle font = 0;
        float fontSize = 1.0f;
        float backgroundPaddingX = 0.0f;
        float backgroundPaddingY = 0.0f;
        float backgroundCornerRadius = 0.0f;
    };

    struct RunRange {
        size_t begin = 0;
        size_t end = 0;
    };

    struct FragmentLayout {
        size_t begin = 0;
        size_t end = 0;
        size_t runIndex = 0;
        float x = 0.0f;
        float textX = 0.0f;
        float textAdvance = 0.0f;
        float advance = 0.0f;
        // 相对文字基线的实际墨迹上下界；背景按墨迹对称扩展，避免字体框中的空下伸区造成视觉上移。
        float inkMinY = 0.0f;
        float inkMaxY = 0.0f;
        LFFontHandle font = 0;
        ResolvedStyle style;
    };

    struct LineLayout {
        size_t begin = 0;
        size_t end = 0;
        float advance = 0.0f;
        float inkMinX = 0.0f;
        float inkMaxX = 0.0f;
        float inkMinY = 0.0f;
        float inkMaxY = 0.0f;
        std::vector<FragmentLayout> fragments;
    };

    struct Layout {
        std::vector<LineLayout> lines;
        float width = 0.0f;
        float height = 0.0f;
        float lineAdvance = 0.0f;
        float firstBaseline = 0.0f;

        bool empty() const { return lines.empty(); }
    };

    struct CachedLayout {
        std::shared_ptr<const Layout> layout;
        LFRenderer* renderer = nullptr;
        float wrapWidth = 0.0f;
        float pixelRatio = 1.0f;
        const LFTextWrap* wrapRules = nullptr;
        uint64_t wrapRulesRevision = 0;
        uint64_t generation = 0;
    };

    struct ActionRegion {
        LFDrawRect rect;
        std::string action;
    };

    LFRenderer* measureContext() const;
    LFSize measureLayout(const LFMeasureInput& input) const;
    float baselineLayout(const LFBaselineInput& input) const;
    std::shared_ptr<const Layout> resolveLayout(
            LFRenderer* renderer,
            float wrapWidth) const;
    std::shared_ptr<const Layout> buildLayout(
            LFRenderer* renderer,
            float wrapWidth) const;
    ResolvedStyle resolveStyle(
            LFRenderer* renderer,
            const LFRichTextStyle& style) const;
    LFTextLineMetrics measureRange(
            LFRenderer* renderer,
            size_t begin,
            size_t end,
            float virtualBaseline) const;
    LineLayout buildLineLayout(
            LFRenderer* renderer,
            size_t begin,
            size_t end) const;
    void replaceRuns(std::vector<LFRichTextRun> runs);
    void invalidateRichLayoutCache();
    void dispatchAction(const LFPoint& point) const;

    std::string m_text;
    std::vector<LFRichTextRun> m_runs;
    std::vector<RunRange> m_runRanges;
    float m_lineHeight = 1.2f;
    LFTextHAlign m_textHAlign = LFTextHAlign::Left;
    LFTextVAlign m_textVAlign = LFTextVAlign::Top;
    ActionCallback m_onAction;
    std::shared_ptr<const LFTextWrap> m_wrapRules;
    mutable uint64_t m_layoutGeneration = 0;
    mutable size_t m_nextLayoutCacheSlot = 0;
    mutable std::array<CachedLayout, 8> m_layoutCache;
    mutable std::vector<ActionRegion> m_actionRegions;
};

#endif // LEAF_LFRICHTEXT_H
