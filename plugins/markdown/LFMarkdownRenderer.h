//
// Markdown renderer built from existing Leaf components.
//

#ifndef LEAF_LFMARKDOWNRENDERER_H
#define LEAF_LFMARKDOWNRENDERER_H

#include "LFMarkdownDocument.h"
#include "LFMarkdownView.h"
#include "view/layout/LFLinear.h"

class LFMarkdownRenderer {
public:
    LFMarkdownRenderer(const LFMarkdownTheme& theme,
                       const LFMarkdownView::LinkCallback& onLinkTap);

    std::shared_ptr<LFLinear> render(const LFMarkdownDocument& document) const;

private:
    void renderBlocks(const std::vector<LFMarkdownBlock>& blocks,
                      const std::shared_ptr<LFLinear>& parent,
                      float defaultGap) const;
    void renderBlock(const LFMarkdownBlock& block,
                     const std::shared_ptr<LFLinear>& parent,
                     float blockGap) const;
    void renderParagraph(const LFMarkdownBlock& block,
                         const std::shared_ptr<LFLinear>& parent,
                         float bottomSpacing) const;
    void renderHeading(const LFMarkdownBlock& block,
                       const std::shared_ptr<LFLinear>& parent) const;
    void renderQuote(const LFMarkdownBlock& block,
                     const std::shared_ptr<LFLinear>& parent,
                     float blockGap) const;
    void renderList(const LFMarkdownBlock& block,
                    const std::shared_ptr<LFLinear>& parent,
                    float bottomSpacing) const;
    void renderCodeBlock(const LFMarkdownBlock& block,
                         const std::shared_ptr<LFLinear>& parent,
                         float blockGap) const;
    void renderThematicBreak(const std::shared_ptr<LFLinear>& parent,
                             float blockGap) const;
    void renderTable(const LFMarkdownBlock& block,
                     const std::shared_ptr<LFLinear>& parent,
                     float blockGap) const;
    void renderImageBlock(const LFMarkdownInline& image,
                          const std::shared_ptr<LFLinear>& parent) const;

    std::shared_ptr<LFNode> renderInlineFlow(
        const std::vector<LFMarkdownInline>& inlines,
        float fontSize,
        uint32_t textColor,
        LFMarkdownTextAlign align = LFMarkdownTextAlign::Left) const;
    std::shared_ptr<LFNode> renderFlexibleInlineFlow(
        const std::vector<LFMarkdownInline>& inlines,
        float fontSize,
        uint32_t textColor,
        LFMarkdownTextAlign align = LFMarkdownTextAlign::Left) const;

    float spacingAfterBlock(const LFMarkdownBlock& current,
                            const LFMarkdownBlock* next,
                            float defaultGap) const;

    std::string flattenInline(const std::vector<LFMarkdownInline>& inlines) const;

    const LFMarkdownTheme& m_theme;
    const LFMarkdownView::LinkCallback& m_onLinkTap;
};

#endif // LEAF_LFMARKDOWNRENDERER_H
