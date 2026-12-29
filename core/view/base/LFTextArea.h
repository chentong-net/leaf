//
// Multi-line text input component.
//

#ifndef LEAF_LFTEXTAREA_H
#define LEAF_LFTEXTAREA_H

#include "event/LFEvent.h"
#include "text/LFFont.h"
#include "view/base/LFNode.h"
#include "view/base/LFTextInputTarget.h"

#include <string>

struct LFTextLayout;
struct LFTextLine;

/**
 * Multi-line text editor with word wrapping and keyboard navigation.
 */
class LFTextArea : public LFNode, public LFTextInputTarget {
public:
    using Ptr = std::shared_ptr<LFTextArea>;
    using TextChangeCallback = std::function<void(const std::string&)>;
    using SubmitCallback = std::function<void(const std::string&)>;
    using ShortcutCallback =
            std::function<bool(LFKeyCode, uint32_t modifiers)>;

    LFTextArea();
    ~LFTextArea() override = default;

    static Ptr create();

    void setText(const std::string& text);
    const std::string& getText() const { return m_text; }
    float getPreferredHeight() const;

    void setPlaceholder(const std::string& placeholder);
    void setFontSize(float fontSize);
    void setFontFamily(const std::string& fontFamily);
    void setTextColor(uint32_t color);
    void setPlaceholderColor(uint32_t color);
    void setCursorColor(uint32_t color);
    void setLineHeight(float lineHeight);
    void setMaxLength(size_t maxLength);

    void setOnChange(TextChangeCallback callback);
    void setOnSubmit(SubmitCallback callback);
    void setOnShortcut(ShortcutCallback callback);

protected:
    void onDrawContent(LFPaint& paint) override;
    void onFocusChanged(bool focused) override;

private:
    void setupEvents();
    void insertText(const std::string& utf8);
    void deleteBackward();
    void deleteForward();
    void deleteSelection();
    void copySelection() const;
    void moveCursorLeft();
    void moveCursorRight();
    void moveCursorVertically(int direction);
    void moveCursorToLineStart();
    void moveCursorToLineEnd();
    void moveCursorToStart();
    void moveCursorToEnd();
    void moveCursorToPoint(float localX, float localY);
    void commitTextChanged();
    void ensureCursorVisible();
    void clearSelection();
    std::pair<size_t, size_t> selectionRange() const;
    std::string selectedText() const;

    float contentWidth() const;
    float contentHeight() const;
    float measureTextWidth(const std::string& text) const;
    float measureCursorOffset(const LFTextLayout& layout,
                              const LFTextLine& line,
                              float lineAdvance) const;
    size_t cursorLineIndex(const LFTextLayout& layout) const;
    LFTextLayout buildLayout(float width) const;
    std::pair<float, float> localToWindow(float x, float y) const;

    static std::string utf8FromCodepoint(uint32_t codepoint);

    std::string m_text;
    std::string m_placeholder;
    std::string m_fontFamily = kLFDefaultFontFamily;
    float m_fontSize = 15.0f;
    float m_lineHeight = 1.55f;
    uint32_t m_textColor = 0xFF111111;
    uint32_t m_placeholderColor = 0xFFA1A1AA;
    uint32_t m_cursorColor = 0xFF18181B;
    size_t m_maxLength = 0;
    size_t m_cursorIndex = 0;
    size_t m_selectionAnchor = 0;
    float m_scrollY = 0.0f;
    bool m_hasSelection = false;

    TextChangeCallback m_onChange;
    SubmitCallback m_onSubmit;
    ShortcutCallback m_onShortcut;
};

#endif // LEAF_LFTEXTAREA_H
