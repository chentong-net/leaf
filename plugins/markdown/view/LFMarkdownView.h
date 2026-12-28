//
// Cross-platform Markdown view composed from existing Leaf components.
//

#ifndef LEAF_LFMARKDOWNVIEW_H
#define LEAF_LFMARKDOWNVIEW_H

#include "LFMarkdownTheme.h"
#include "view/layout/LFBox.h"

#include <string>

class LFLinear;
class LFScrollView;

class LFMarkdownView : public LFBox {
public:
    using Ptr = std::shared_ptr<LFMarkdownView>;
    using LinkCallback = LFMarkdownLinkCallback;

    static Ptr create();

    LFMarkdownView();
    ~LFMarkdownView() override = default;

    void setMarkdown(const std::string& markdown);
    const std::string& getMarkdown() const { return m_markdown; }

    void setTheme(const LFMarkdownTheme& theme);
    const LFMarkdownTheme& getTheme() const { return m_theme; }

    void setOnLinkTap(LinkCallback callback);

private:
    void rebuild();

    std::string m_markdown;
    LFMarkdownTheme m_theme;
    LinkCallback m_onLinkTap;
    std::shared_ptr<LFScrollView> m_scrollView;
    std::shared_ptr<LFLinear> m_content;
};

#endif // LEAF_LFMARKDOWNVIEW_H
