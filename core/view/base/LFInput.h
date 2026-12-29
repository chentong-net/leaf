//
// Created by Chen Tong on 2026/2/12.
//

#ifndef LEAF_LFINPUT_H
#define LEAF_LFINPUT_H

#include "event/LFEvent.h"
#include "text/LFFont.h"
#include "view/base/LFNode.h"
#include "view/base/LFTextInputTarget.h"
#include <utility>

/**
 * 单行输入框组件
 */
class LFInput : public LFNode, public LFTextInputTarget {
public:
    using Ptr = std::shared_ptr<LFInput>;
    using TextChangeCallback = std::function<void(const std::string&)>;
    using SubmitCallback = std::function<void(const std::string&)>;
    using ShortcutCallback =
            std::function<bool(LFKeyCode, uint32_t modifiers)>;

    LFInput();
    virtual ~LFInput() = default;

    static Ptr create();

    void setText(const std::string& text);
    const std::string& getText() const { return m_text; }

    void setPlaceholder(const std::string& placeholder);
    void setFontSize(float fontSize);
    void setFontFamily(const std::string& fontFamily);
    void setTextColor(uint32_t color);
    void setPlaceholderColor(uint32_t color);
    void setCursorColor(uint32_t color);
    void setMaxLength(size_t maxLength);
    void setPasswordMode(bool enabled);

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
    void moveCursorToStart();
    void moveCursorToEnd();
    void commitTextChanged();
    void clearSelection();
    std::pair<size_t, size_t> selectionRange() const;
    std::string selectedText() const;

    std::string getDisplayText() const;
    size_t cursorCodepointIndex() const;
    float measureTextWidth(const std::string& text) const;
    float measureCursorOffset() const;
    void ensureCursorVisible(float contentWidth);
    std::pair<float, float> localToWindow(float x, float y) const;

    static size_t prevGraphemeIndex(const std::string& text, size_t index);
    static size_t nextGraphemeIndex(const std::string& text, size_t index);
    static size_t graphemeCount(const std::string& text);
    static size_t graphemeCountUntilByte(const std::string& text, size_t byteIndex);
    static size_t graphemeBoundaryAtOrBefore(const std::string& text, size_t byteIndex);
    static std::string utf8FromCodepoint(uint32_t codepoint);

    std::string m_text;
    std::string m_placeholder;
    std::string m_fontFamily = kLFDefaultFontFamily;
    float m_fontSize = 16.0f;
    uint32_t m_textColor = 0xFF111111;
    uint32_t m_placeholderColor = 0xFF999999;
    uint32_t m_cursorColor = 0xFF222222;
    size_t m_maxLength = 0; // 0表示不限制
    size_t m_cursorIndex = 0; // UTF-8字节索引
    size_t m_selectionAnchor = 0;
    float m_scrollX = 0.0f;
    bool m_passwordMode = false;
    bool m_hasSelection = false;

    TextChangeCallback m_onChange;
    SubmitCallback m_onSubmit;
    ShortcutCallback m_onShortcut;
};

#endif // LEAF_LFINPUT_H
