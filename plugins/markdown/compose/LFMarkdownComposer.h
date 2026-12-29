#ifndef LEAF_LFMARKDOWNCOMPOSER_H
#define LEAF_LFMARKDOWNCOMPOSER_H

#include "LFMarkdownTheme.h"
#include "model/LFMarkdownDocument.h"
#include "view/layout/LFLinear.h"

class LFTextWrap;

/**
 * 将 Markdown 语法树组合为 Leaf 核心组件树。
 *
 * Composer 只负责选择、配置和排列组件，不解析 Markdown 源码，也不直接调用
 * 底层绘制接口。一次 compose 调用创建的组件树由调用方持有。
 */
class LFMarkdownComposer {
public:
    LFMarkdownComposer(const LFMarkdownTheme& theme,
                       const LFMarkdownLinkCallback& onLinkTap);

    std::shared_ptr<LFLinear> compose(const LFMarkdownDocument& document) const;

private:
    void composeBlocks(const std::vector<LFMarkdownBlock>& blocks,
                       const std::shared_ptr<LFLinear>& parent,
                       float defaultGap) const;
    void composeBlock(const LFMarkdownBlock& block,
                      const std::shared_ptr<LFLinear>& parent,
                      float blockGap) const;
    void composeParagraph(const LFMarkdownBlock& block,
                          const std::shared_ptr<LFLinear>& parent,
                          float bottomSpacing) const;
    void composeHeading(const LFMarkdownBlock& block,
                        const std::shared_ptr<LFLinear>& parent) const;
    void composeQuote(const LFMarkdownBlock& block,
                      const std::shared_ptr<LFLinear>& parent,
                      float blockGap) const;
    void composeList(const LFMarkdownBlock& block,
                     const std::shared_ptr<LFLinear>& parent,
                     float bottomSpacing) const;
    void composeCodeBlock(const LFMarkdownBlock& block,
                          const std::shared_ptr<LFLinear>& parent,
                          float blockGap) const;
    void composeThematicBreak(const std::shared_ptr<LFLinear>& parent,
                              float blockGap) const;
    void composeTable(const LFMarkdownBlock& block,
                      const std::shared_ptr<LFLinear>& parent,
                      float blockGap) const;
    void composeImageBlock(const LFMarkdownInline& image,
                           const std::shared_ptr<LFLinear>& parent) const;
    void composeDisplayMath(const LFMarkdownBlock& block,
                            const std::shared_ptr<LFLinear>& parent,
                            float blockGap) const;

    std::shared_ptr<LFNode> composeInlineFlow(
        const std::vector<LFMarkdownInline>& inlines,
        float fontSize,
        uint32_t textColor,
        LFMarkdownTextAlign align = LFMarkdownTextAlign::Left) const;
    std::shared_ptr<LFNode> composeFlexibleInlineFlow(
        const std::vector<LFMarkdownInline>& inlines,
        float fontSize,
        uint32_t textColor,
        LFMarkdownTextAlign align = LFMarkdownTextAlign::Left,
        LFFontWeight defaultWeight = LFFontWeight::Regular,
        float lineHeightOverride = 0.0f) const;

    float spacingAfterBlock(const LFMarkdownBlock& current,
                            const LFMarkdownBlock* next,
                            float defaultGap) const;

    std::string flattenInline(const std::vector<LFMarkdownInline>& inlines) const;

    const LFMarkdownTheme& m_theme;
    const LFMarkdownLinkCallback& m_onLinkTap;
    std::shared_ptr<const LFTextWrap> m_wrapRules;
};

#endif // LEAF_LFMARKDOWNCOMPOSER_H
