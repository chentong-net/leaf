//
// Multi-line text input component.
//

#include "view/base/LFTextArea.h"

#include "LFClipboard.h"
#include "LFEngine.h"
#include "gesture/LFGestureRecognizer.h"
#include "text/LFTextLayout.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string_view>
#include <utility>

namespace {

constexpr float kCursorWidth = 1.2f;
constexpr float kCursorGap = 1.0f;

LFFontHandle resolveFont(LFRenderer* renderer, const std::string& family) {
    if (!renderer) return 0;
    LFFontHandle font = renderer->findFont(family);
    if (font == 0) {
        font = renderer->findFont(kLFDefaultFontFamily);
    }
    return font;
}

LFTextLayout buildTextLayout(
        LFRenderer* renderer,
        LFFontHandle font,
        const std::string& text,
        float fontSize,
        float lineHeight,
        float wrapWidth) {
    if (!renderer || font == 0 || text.empty()) {
        return {};
    }

    const LFFontMetrics fontMetrics =
            renderer->measureFontMetrics(font, fontSize, lineHeight);
    float ascender = fontMetrics.ascender;
    float naturalLineHeight = fontMetrics.lineHeight;
    if (!std::isfinite(naturalLineHeight) || naturalLineHeight <= 0.0f) {
        naturalLineHeight = std::max(1.0f, fontSize);
    }
    if (!std::isfinite(ascender) || ascender <= 0.0f) {
        ascender = naturalLineHeight;
    }

    LFTextLayoutOptions options;
    options.wrapWidth = wrapWidth;
    options.lineAdvance = std::max(1.0f, naturalLineHeight * lineHeight);
    options.naturalLineHeight = naturalLineHeight;
    options.firstBaseline = ascender;

    return LFTextLayoutBuilder::build(
            text,
            options,
            [renderer, font, fontSize, lineHeight](std::string_view value) {
                const LFTextBounds bounds = renderer->measureTextInkBounds(
                        font,
                        fontSize,
                        lineHeight,
                        value);
                LFTextLineMetrics metrics;
                metrics.advance = bounds.advance;
                metrics.inkMinX = bounds.minX;
                metrics.inkMaxX = bounds.maxX;
                metrics.inkMinY = bounds.minY;
                metrics.inkMaxY = bounds.maxY;
                return metrics;
            });
}

size_t nextGrapheme(const std::string& text, size_t index) {
    return LFNextGraphemeBoundary(text, index);
}

size_t previousGrapheme(const std::string& text, size_t index) {
    return LFPreviousGraphemeBoundary(text, index);
}

bool textEndsWithNewline(const std::string& text) {
    return !text.empty() && text.back() == '\n';
}

bool isHorizontalWhitespace(std::string_view text) {
    return std::all_of(
        text.begin(),
        text.end(),
        [](char value) {
            return value == ' ' || value == '\t';
        }
    );
}

size_t lineStartAt(const LFTextLayout& layout, size_t textSize, size_t index) {
    if (index < layout.lines.size()) {
        return layout.lines[index].begin;
    }
    return textSize;
}

size_t lineEndAt(const LFTextLayout& layout, size_t textSize, size_t index) {
    if (index < layout.lines.size()) {
        return layout.lines[index].end;
    }
    return textSize;
}

float layoutHeight(const LFTextLayout& layout, float fallbackLineAdvance) {
    if (!layout.lines.empty()) {
        return std::max(
                fallbackLineAdvance,
                static_cast<float>(layout.lines.size()) * layout.lineAdvance);
    }
    return fallbackLineAdvance;
}

} // namespace

LFTextArea::LFTextArea() {
    setFocusable(true);
    setTouchEnabled(true);

    setWidth(220.0f);
    setHeight(88.0f);
    setPadding(LFLayoutEdge::Horizontal, 2.0f);
    setPadding(LFLayoutEdge::Vertical, 5.0f);
    setBackgroundColor(0x00000000);
    setupEvents();
}

LFTextArea::Ptr LFTextArea::create() {
    return std::make_shared<LFTextArea>();
}

void LFTextArea::setText(const std::string& text) {
    if (m_text == text) return;
    m_text = text;
    m_cursorIndex = std::min(m_cursorIndex, m_text.size());
    m_cursorIndex = previousGrapheme(m_text, m_cursorIndex + 1);
    if (m_cursorIndex > m_text.size()) {
        m_cursorIndex = m_text.size();
    }
    m_scrollY = 0.0f;
    clearSelection();
    markDirty();
}

float LFTextArea::getPreferredHeight() const {
    const LFLayoutFrame& frame = getLayoutFrame();
    const LFTextLayout layout = buildLayout(contentWidth());
    const float fallbackLineHeight = std::max(
            1.0f,
            m_fontSize * m_lineHeight);
    return layoutHeight(layout, fallbackLineHeight) +
            frame.padding.top +
            frame.padding.bottom +
            frame.border.top +
            frame.border.bottom;
}

void LFTextArea::setPlaceholder(const std::string& placeholder) {
    if (m_placeholder == placeholder) return;
    m_placeholder = placeholder;
    markDirty();
}

void LFTextArea::setFontSize(float fontSize) {
    const float value = std::max(1.0f, fontSize);
    if (m_fontSize == value) return;
    m_fontSize = value;
    markDirty();
}

void LFTextArea::setFontFamily(const std::string& fontFamily) {
    if (m_fontFamily == fontFamily) return;
    m_fontFamily = fontFamily;
    markDirty();
}

void LFTextArea::setTextColor(uint32_t color) {
    if (m_textColor == color) return;
    m_textColor = color;
    markDirty();
}

void LFTextArea::setPlaceholderColor(uint32_t color) {
    if (m_placeholderColor == color) return;
    m_placeholderColor = color;
    markDirty();
}

void LFTextArea::setCursorColor(uint32_t color) {
    if (m_cursorColor == color) return;
    m_cursorColor = color;
    markDirty();
}

void LFTextArea::setLineHeight(float lineHeight) {
    const float value = std::isfinite(lineHeight) && lineHeight > 0.0f
            ? lineHeight
            : 1.0f;
    if (m_lineHeight == value) return;
    m_lineHeight = value;
    markDirty();
}

void LFTextArea::setMaxLength(size_t maxLength) {
    if (m_maxLength == maxLength) return;
    m_maxLength = maxLength;

    if (m_maxLength > 0 && LFGraphemeCount(m_text) > m_maxLength) {
        std::string truncated;
        size_t index = 0;
        size_t count = 0;
        while (index < m_text.size() && count < m_maxLength) {
            const size_t next = nextGrapheme(m_text, index);
            if (next <= index) break;
            truncated.append(m_text, index, next - index);
            index = next;
            ++count;
        }
        m_text = std::move(truncated);
        m_cursorIndex = std::min(m_cursorIndex, m_text.size());
        clearSelection();
        commitTextChanged();
    } else {
        markDirty();
    }
}

void LFTextArea::setOnChange(TextChangeCallback callback) {
    m_onChange = std::move(callback);
}

void LFTextArea::setOnSubmit(SubmitCallback callback) {
    m_onSubmit = std::move(callback);
}

void LFTextArea::setOnShortcut(ShortcutCallback callback) {
    m_onShortcut = std::move(callback);
}

void LFTextArea::setupEvents() {
    auto focusTap = std::make_shared<LFTapGestureRecognizer>();
    // Focus is resolved by tap arbitration; duration must not exclude stationary presses.
    focusTap->setMaxTapDuration(std::numeric_limits<float>::max());
    focusTap->setOnTap([this](const LFPoint& point) {
        requestFocus();
        clearSelection();
        float localX = point.x;
        float localY = point.y;
        if (convertWindowPointToLocal(point.x, point.y, localX, localY)) {
            moveCursorToPoint(localX, localY);
        }
        markDirty();
    });
    addGestureRecognizer(focusTap);

    setOnCharInput([this](LFKeyEvent& event) {
        if (!hasFocus() || event.codepoint == 0 || event.codepoint < 32) return;
        if ((event.modifiers & LFKeyModCtrl) ||
            (event.modifiers & LFKeyModAlt) ||
            (event.modifiers & LFKeyModSuper)) {
            return;
        }
        insertText(utf8FromCodepoint(event.codepoint));
    });

    setOnKeyDown([this](LFKeyEvent& event) {
        if (!hasFocus()) return;
        if (m_onShortcut &&
            m_onShortcut(event.keyCode, event.modifiers)) {
            return;
        }

        const bool command = (event.modifiers &
                (LFKeyModSuper | LFKeyModCtrl)) != 0;
        if (command) {
            if (event.keyCode == LFKeyCode::KeyA) {
                m_selectionAnchor = 0;
                m_cursorIndex = m_text.size();
                m_hasSelection = m_cursorIndex > 0;
                markDirty();
                return;
            }
            if (event.keyCode == LFKeyCode::KeyC) {
                copySelection();
                return;
            }
            if (event.keyCode == LFKeyCode::KeyX) {
                copySelection();
                deleteSelection();
                return;
            }
            if (event.keyCode == LFKeyCode::KeyV) {
                std::string clipboard = LFClipboard::readText();
                if (!clipboard.empty()) {
                    std::string normalized;
                    normalized.reserve(clipboard.size());
                    for (size_t index = 0;
                         index < clipboard.size();
                         ++index) {
                        if (clipboard[index] == '\r' &&
                            index + 1 < clipboard.size() &&
                            clipboard[index + 1] == '\n') {
                            continue;
                        }
                        normalized.push_back(clipboard[index]);
                    }
                    insertText(normalized);
                }
                return;
            }
        }

        switch (event.keyCode) {
            case LFKeyCode::Backspace:
                deleteBackward();
                break;
            case LFKeyCode::Delete:
                deleteForward();
                break;
            case LFKeyCode::Left:
                moveCursorLeft();
                break;
            case LFKeyCode::Right:
                moveCursorRight();
                break;
            case LFKeyCode::Up:
                moveCursorVertically(-1);
                break;
            case LFKeyCode::Down:
                moveCursorVertically(1);
                break;
            case LFKeyCode::Home:
                moveCursorToLineStart();
                break;
            case LFKeyCode::End:
                moveCursorToLineEnd();
                break;
            case LFKeyCode::Enter:
                if ((event.modifiers & LFKeyModShift) || !m_onSubmit) {
                    insertText("\n");
                } else {
                    m_onSubmit(m_text);
                }
                break;
            case LFKeyCode::Escape:
                clearFocus();
                break;
            default:
                break;
        }
    });
}

void LFTextArea::insertText(const std::string& utf8) {
    if (utf8.empty()) return;

    const auto [selectionBegin, selectionEnd] = selectionRange();
    const size_t selectedCount = m_hasSelection
            ? LFGraphemeCount(m_text.substr(
                      selectionBegin,
                      selectionEnd - selectionBegin))
            : 0;
    if (m_maxLength > 0) {
        const size_t currentCount = LFGraphemeCount(m_text);
        const size_t appendCount = LFGraphemeCount(utf8);
        if (currentCount - selectedCount + appendCount > m_maxLength) {
            return;
        }
    }

    if (m_hasSelection) {
        m_text.erase(selectionBegin, selectionEnd - selectionBegin);
        m_cursorIndex = selectionBegin;
        clearSelection();
    }
    m_text.insert(m_cursorIndex, utf8);
    m_cursorIndex += utf8.size();
    ensureCursorVisible();
    commitTextChanged();
}

void LFTextArea::deleteBackward() {
    if (m_hasSelection) {
        deleteSelection();
        return;
    }
    if (m_cursorIndex == 0 || m_text.empty()) return;
    const size_t previous = previousGrapheme(m_text, m_cursorIndex);
    if (previous >= m_cursorIndex) return;
    m_text.erase(previous, m_cursorIndex - previous);
    m_cursorIndex = previous;
    ensureCursorVisible();
    commitTextChanged();
}

void LFTextArea::deleteForward() {
    if (m_hasSelection) {
        deleteSelection();
        return;
    }
    if (m_cursorIndex >= m_text.size() || m_text.empty()) return;
    const size_t next = nextGrapheme(m_text, m_cursorIndex);
    if (next <= m_cursorIndex) return;
    m_text.erase(m_cursorIndex, next - m_cursorIndex);
    commitTextChanged();
}

void LFTextArea::moveCursorLeft() {
    clearSelection();
    if (m_cursorIndex == 0) return;
    m_cursorIndex = previousGrapheme(m_text, m_cursorIndex);
    ensureCursorVisible();
    markDirty();
}

void LFTextArea::moveCursorRight() {
    clearSelection();
    if (m_cursorIndex >= m_text.size()) return;
    m_cursorIndex = nextGrapheme(m_text, m_cursorIndex);
    ensureCursorVisible();
    markDirty();
}

void LFTextArea::moveCursorVertically(int direction) {
    clearSelection();
    if (direction == 0) return;

    const LFTextLayout layout = buildLayout(contentWidth());
    const size_t lineCount = layout.lines.size() + (textEndsWithNewline(m_text) ? 1 : 0);
    if (lineCount == 0) return;

    const size_t currentLine = std::min(cursorLineIndex(layout), lineCount - 1);
    if (direction < 0 && currentLine == 0) return;
    if (direction > 0 && currentLine + 1 >= lineCount) return;
    const int targetRaw = static_cast<int>(currentLine) + direction;
    if (targetRaw < 0) return;

    const size_t currentStart = lineStartAt(layout, m_text.size(), currentLine);
    const size_t currentEnd = lineEndAt(layout, m_text.size(), currentLine);
    const size_t measuredEnd = std::clamp(m_cursorIndex, currentStart, currentEnd);
    const float targetX = measureTextWidth(
            m_text.substr(currentStart, measuredEnd - currentStart));

    const size_t targetLine = static_cast<size_t>(targetRaw);
    const size_t begin = lineStartAt(layout, m_text.size(), targetLine);
    const size_t end = lineEndAt(layout, m_text.size(), targetLine);
    size_t best = begin;
    float bestDistance = std::numeric_limits<float>::infinity();
    size_t candidate = begin;
    while (true) {
        const float width = measureTextWidth(m_text.substr(begin, candidate - begin));
        const float distance = std::abs(width - targetX);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = candidate;
        }
        if (candidate >= end) break;
        const size_t next = nextGrapheme(m_text, candidate);
        if (next <= candidate) break;
        candidate = next;
    }

    m_cursorIndex = best;
    ensureCursorVisible();
    markDirty();
}

void LFTextArea::moveCursorToLineStart() {
    clearSelection();
    const LFTextLayout layout = buildLayout(contentWidth());
    m_cursorIndex = lineStartAt(layout, m_text.size(), cursorLineIndex(layout));
    ensureCursorVisible();
    markDirty();
}

void LFTextArea::moveCursorToLineEnd() {
    clearSelection();
    const LFTextLayout layout = buildLayout(contentWidth());
    m_cursorIndex = lineEndAt(layout, m_text.size(), cursorLineIndex(layout));
    ensureCursorVisible();
    markDirty();
}

void LFTextArea::moveCursorToStart() {
    clearSelection();
    if (m_cursorIndex == 0) return;
    m_cursorIndex = 0;
    ensureCursorVisible();
    markDirty();
}

void LFTextArea::moveCursorToEnd() {
    clearSelection();
    if (m_cursorIndex == m_text.size()) return;
    m_cursorIndex = m_text.size();
    ensureCursorVisible();
    markDirty();
}

void LFTextArea::moveCursorToPoint(float localX, float localY) {
    const LFTextLayout layout = buildLayout(contentWidth());
    if (layout.lines.empty()) {
        m_cursorIndex = m_text.size();
        return;
    }

    const LFLayoutFrame& frame = getLayoutFrame();
    const float contentX = frame.padding.left + frame.border.left;
    const float contentY = frame.padding.top + frame.border.top;
    const float relativeY = localY - contentY + m_scrollY;
    const float rawLineIndex = relativeY / std::max(1.0f, layout.lineAdvance);
    const size_t lineIndex = std::min(
            static_cast<size_t>(std::max(0.0f, std::floor(rawLineIndex))),
            layout.lines.size() - 1);
    const LFTextLine& line = layout.lines[lineIndex];
    const float targetX = std::max(0.0f, localX - contentX);

    size_t best = line.begin;
    float bestDistance = std::numeric_limits<float>::infinity();
    size_t candidate = line.begin;
    while (true) {
        const float width = measureTextWidth(
                m_text.substr(line.begin, candidate - line.begin));
        const float distance = std::abs(width - targetX);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = candidate;
        }
        if (candidate >= line.end) break;
        const size_t next = nextGrapheme(m_text, candidate);
        if (next <= candidate) break;
        candidate = next;
    }
    m_cursorIndex = best;
}

void LFTextArea::commitTextChanged() {
    m_cursorIndex = std::min(m_cursorIndex, m_text.size());
    if (m_onChange) {
        m_onChange(m_text);
    }
    markDirty();
}

void LFTextArea::deleteSelection() {
    if (!m_hasSelection || m_text.empty()) {
        clearSelection();
        return;
    }
    const auto [begin, end] = selectionRange();
    m_text.erase(begin, end - begin);
    m_cursorIndex = begin;
    clearSelection();
    ensureCursorVisible();
    commitTextChanged();
}

void LFTextArea::copySelection() const {
    if (!m_hasSelection) return;
    const std::string text = selectedText();
    if (!text.empty()) {
        LFClipboard::writeText(text);
    }
}

void LFTextArea::clearSelection() {
    m_hasSelection = false;
    m_selectionAnchor = m_cursorIndex;
}

std::pair<size_t, size_t> LFTextArea::selectionRange() const {
    if (!m_hasSelection) return {m_cursorIndex, m_cursorIndex};
    return {
            std::min(m_selectionAnchor, m_cursorIndex),
            std::max(m_selectionAnchor, m_cursorIndex)
    };
}

std::string LFTextArea::selectedText() const {
    const auto [begin, end] = selectionRange();
    if (begin >= end || end > m_text.size()) return {};
    return m_text.substr(begin, end - begin);
}

void LFTextArea::ensureCursorVisible() {
    const LFTextLayout layout = buildLayout(contentWidth());
    if (layout.lines.empty()) {
        m_scrollY = 0.0f;
        return;
    }

    const size_t lineCount = layout.lines.size() + (textEndsWithNewline(m_text) ? 1 : 0);
    const size_t cursorLine = std::min(cursorLineIndex(layout), lineCount - 1);
    const float visibleHeight = std::max(0.0f, contentHeight());
    const float cursorTop = static_cast<float>(cursorLine) * layout.lineAdvance;
    const float cursorBottom = cursorTop + layout.lineAdvance;

    if (cursorTop < m_scrollY) {
        m_scrollY = cursorTop;
    } else if (cursorBottom > m_scrollY + visibleHeight) {
        m_scrollY = cursorBottom - visibleHeight;
    }

    const float maxScroll = std::max(
            0.0f,
            layoutHeight(layout, m_fontSize * m_lineHeight) - visibleHeight);
    m_scrollY = std::clamp(m_scrollY, 0.0f, maxScroll);
}

float LFTextArea::contentWidth() const {
    const LFLayoutFrame& frame = getLayoutFrame();
    return std::max(
            0.0f,
            getLayoutWidth() -
            frame.padding.left -
            frame.padding.right -
            frame.border.left -
            frame.border.right);
}

float LFTextArea::contentHeight() const {
    const LFLayoutFrame& frame = getLayoutFrame();
    return std::max(
            0.0f,
            getLayoutHeight() -
            frame.padding.top -
            frame.padding.bottom -
            frame.border.top -
            frame.border.bottom);
}

float LFTextArea::measureTextWidth(const std::string& text) const {
    if (text.empty()) return 0.0f;
    LFRenderer* renderer = LFEngine::getInstance().getRenderer();
    const LFFontHandle font = resolveFont(renderer, m_fontFamily);
    if (!renderer || font == 0) return 0.0f;
    return renderer->measureTextInkBounds(
            font,
            m_fontSize,
            m_lineHeight,
            text).advance;
}

float LFTextArea::measureCursorOffset(
        const LFTextLayout& layout,
        const LFTextLine& line,
        float lineAdvance) const {
    (void)lineAdvance;
    const size_t begin = line.begin;
    size_t end = std::clamp(m_cursorIndex, line.begin, line.end);
    if (m_cursorIndex > line.end &&
        m_cursorIndex <= m_text.size() &&
        isHorizontalWhitespace(std::string_view(m_text).substr(
            line.end,
            m_cursorIndex - line.end))) {
        end = m_cursorIndex;
    }
    const size_t from = std::min(begin, end);
    return measureTextWidth(m_text.substr(from, end - from));
}

size_t LFTextArea::cursorLineIndex(const LFTextLayout& layout) const {
    if (layout.lines.empty()) return 0;
    for (size_t index = 0; index < layout.lines.size(); ++index) {
        const LFTextLine& line = layout.lines[index];
        if (m_cursorIndex >= line.begin && m_cursorIndex <= line.end) {
            return index;
        }
        const size_t nextBegin = index + 1 < layout.lines.size()
                ? layout.lines[index + 1].begin
                : m_text.size();
        if (m_cursorIndex > line.end &&
            m_cursorIndex <= nextBegin &&
            isHorizontalWhitespace(std::string_view(m_text).substr(
                line.end,
                nextBegin - line.end))) {
            return index;
        }
    }
    return layout.lines.size();
}

LFTextLayout LFTextArea::buildLayout(float width) const {
    LFRenderer* renderer = LFEngine::getInstance().getRenderer();
    const LFFontHandle font = resolveFont(renderer, m_fontFamily);
    return buildTextLayout(
            renderer,
            font,
            m_text,
            m_fontSize,
            m_lineHeight,
            width);
}

std::pair<float, float> LFTextArea::localToWindow(float x, float y) const {
    float outX = x;
    float outY = y;
    convertLocalPointToWindow(outX, outY);
    return {outX, outY};
}

std::string LFTextArea::utf8FromCodepoint(uint32_t codepoint) {
    if (codepoint > 0x10FFFF ||
        (codepoint >= 0xD800 && codepoint <= 0xDFFF)) {
        return {};
    }

    std::string out;
    if (codepoint <= 0x7F) {
        out.push_back(static_cast<char>(codepoint));
    } else if (codepoint <= 0x7FF) {
        out.push_back(static_cast<char>(0xC0 | ((codepoint >> 6) & 0x1F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else if (codepoint <= 0xFFFF) {
        out.push_back(static_cast<char>(0xE0 | ((codepoint >> 12) & 0x0F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    } else {
        out.push_back(static_cast<char>(0xF0 | ((codepoint >> 18) & 0x07)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F)));
        out.push_back(static_cast<char>(0x80 | (codepoint & 0x3F)));
    }
    return out;
}

void LFTextArea::onDrawContent(LFPaint& paint) {
    LFRenderer* renderer = LFEngine::getInstance().getRenderer();
    if (!renderer) return;

    const LFFontHandle font = resolveFont(renderer, m_fontFamily);
    if (font == 0) return;

    const LFLayoutFrame& frame = getLayoutFrame();
    const float contentX = frame.padding.left + frame.border.left;
    const float contentY = frame.padding.top + frame.border.top;
    const float width = contentWidth();
    const float height = contentHeight();
    if (width <= 0.0f || height <= 0.0f) return;

    const LFTextLayout layout = buildLayout(width);
    ensureCursorVisible();

    paint.pushState();
    paint.clipRect({contentX, contentY, width, height});
    paint.translate(0.0f, -m_scrollY);

    const float lineAdvance = layout.lines.empty()
            ? std::max(1.0f, m_fontSize * m_lineHeight)
            : layout.lineAdvance;
    const auto measureInkBounds = [&](std::string_view value) {
        return renderer->measureTextInkBounds(
                font,
                m_fontSize,
                m_lineHeight,
                value);
    };

    if (m_text.empty()) {
        if (!m_placeholder.empty()) {
            const LFTextLayout placeholderLayout = buildTextLayout(
                    renderer,
                    font,
                    m_placeholder,
                    m_fontSize,
                    m_lineHeight,
                    width);
            if (placeholderLayout.lines.empty()) {
                const LFTextBounds bounds = measureInkBounds(m_placeholder);
                const float inkHeight = std::max(
                        0.0f,
                        bounds.maxY - bounds.minY);
                const float lineTop =
                        contentY + std::max(
                                0.0f,
                                (lineAdvance - inkHeight) * 0.5f);
                LFTextDraw placeholder;
                placeholder.font = font;
                placeholder.text = m_placeholder;
                placeholder.x = contentX;
                placeholder.y = lineTop - bounds.minY;
                placeholder.visualBounds = {
                        contentX,
                        lineTop,
                        std::max(0.0f, width),
                        inkHeight
                };
                placeholder.fontSize = m_fontSize;
                placeholder.lineHeight = m_lineHeight;
                placeholder.color = m_placeholderColor;
                placeholder.origin = LFTextOrigin::Top;
                paint.drawText(placeholder);
            } else {
                for (size_t index = 0;
                     index < placeholderLayout.lines.size();
                     ++index) {
                    const LFTextLine& line = placeholderLayout.lines[index];
                    if (line.end <= line.begin) continue;
                    const std::string_view lineText =
                            std::string_view(m_placeholder).substr(
                                    line.begin,
                                    line.end - line.begin);
                    const LFTextBounds bounds = measureInkBounds(lineText);
                    const float inkHeight = std::max(
                            0.0f,
                            bounds.maxY - bounds.minY);
                    if (inkHeight <= 0.0f) continue;
                    const float lineTop =
                            contentY +
                            static_cast<float>(index) *
                                    placeholderLayout.lineAdvance +
                            std::max(
                                    0.0f,
                                    (placeholderLayout.lineAdvance -
                                     inkHeight) * 0.5f);
                    LFTextDraw placeholder;
                    placeholder.font = font;
                    // lineText views m_placeholder, which outlives drawText();
                    // a temporary std::string here would leave a dangling view.
                    placeholder.text = lineText;
                    placeholder.x = contentX;
                    placeholder.y = lineTop - bounds.minY;
                    placeholder.visualBounds = {
                            contentX,
                            lineTop,
                            std::max(0.0f, width),
                            inkHeight
                    };
                    placeholder.fontSize = m_fontSize;
                    placeholder.lineHeight = m_lineHeight;
                    placeholder.color = m_placeholderColor;
                    placeholder.origin = LFTextOrigin::Top;
                    paint.drawText(placeholder);
                }
            }
        }
    } else {
        for (size_t index = 0; index < layout.lines.size(); ++index) {
            const LFTextLine& line = layout.lines[index];
            if (line.end <= line.begin) continue;

            if (m_hasSelection) {
                const auto [selectionBegin, selectionEnd] = selectionRange();
                const size_t begin = std::max(line.begin, selectionBegin);
                const size_t end = std::min(line.end, selectionEnd);
                if (begin < end) {
                    const float selectionX = contentX +
                            measureTextWidth(m_text.substr(
                                    line.begin,
                                    begin - line.begin));
                    const float selectionWidth = measureTextWidth(
                            m_text.substr(begin, end - begin));
                    paint.drawRoundedRect(
                            {
                                    selectionX,
                                    contentY +
                                            static_cast<float>(index) *
                                                    lineAdvance,
                                    std::max(selectionWidth, kCursorWidth),
                                    lineAdvance
                            },
                            2.0f,
                            0x663B82F6);
                }
            }

            const std::string_view lineText = std::string_view(m_text).substr(
                    line.begin,
                    line.end - line.begin);
            const LFTextBounds bounds = measureInkBounds(lineText);
            const float inkHeight = std::max(
                    0.0f,
                    bounds.maxY - bounds.minY);
            if (inkHeight <= 0.0f) continue;
            const float lineTop = contentY +
                    static_cast<float>(index) * lineAdvance +
                    std::max(
                            0.0f,
                            (lineAdvance - inkHeight) * 0.5f);

            LFTextDraw text;
            text.font = font;
            text.text = lineText;
            text.x = contentX;
            text.y = lineTop - bounds.minY;
            text.visualBounds = {
                    contentX,
                    lineTop,
                    width,
                    inkHeight
            };
            text.fontSize = m_fontSize;
            text.lineHeight = m_lineHeight;
            text.color = m_textColor;
            text.origin = LFTextOrigin::Top;
            paint.drawText(text);
        }
    }

    if (hasFocus()) {
        const size_t lineIndex = std::min(
                cursorLineIndex(layout),
                layout.lines.empty()
                        ? static_cast<size_t>(0)
                        : layout.lines.size());

        LFTextLine virtualLine;
        virtualLine.begin = m_text.size();
        virtualLine.end = m_text.size();
        const LFTextLine& line = lineIndex < layout.lines.size()
                ? layout.lines[lineIndex]
                : virtualLine;
        const float cursorX = contentX + kCursorGap +
                measureCursorOffset(
                        layout,
                        line,
                        lineAdvance);
        const std::string_view cursorLineText =
                m_text.empty()
                ? std::string_view(m_placeholder)
                : lineIndex < layout.lines.size()
                ? std::string_view(m_text).substr(
                        line.begin,
                        line.end - line.begin)
                : std::string_view();
        const LFTextBounds bounds = measureInkBounds(cursorLineText);
        const float inkHeight = std::max(
                0.0f,
                bounds.maxY - bounds.minY);
        const LFFontMetrics metrics =
                renderer->measureFontMetrics(font, m_fontSize, m_lineHeight);
        const float fallbackHeight = std::max(
                std::isfinite(metrics.lineHeight)
                        ? metrics.lineHeight
                        : 0.0f,
                m_fontSize * 1.3f);
        const float lineTop = contentY +
                static_cast<float>(lineIndex) * lineAdvance;
        const float visualTop = inkHeight > 0.0f
                ? lineTop + std::max(
                        0.0f,
                        (lineAdvance - inkHeight) * 0.5f)
                : lineTop;
        const float visualCenter = inkHeight > 0.0f
                ? visualTop + inkHeight * 0.5f
                : lineTop + lineAdvance * 0.5f;
        const float cursorHeight = std::min(
                lineAdvance,
                std::max(fallbackHeight, inkHeight));
        const bool hasInk = inkHeight > 0.0f;
        const float cursorTop = hasInk
                ? visualCenter - cursorHeight * 0.5f
                : lineTop;
        const float cursorBottom = cursorTop + cursorHeight;

        auto cursorInWindow = localToWindow(cursorX, cursorBottom);
        LFEngine::getInstance().updateTextInputCursor(
                cursorInWindow.first,
                cursorInWindow.second,
                cursorHeight);

        const double elapsed = LFEngine::getInstance().getElapsedTime();
        if (std::fmod(elapsed, 1.0) < 0.5) {
            paint.drawLine(
                    cursorX,
                    cursorTop,
                    cursorX,
                    cursorBottom,
                    m_cursorColor,
                    kCursorWidth,
                    LFStrokeCap::Round);
        }
    }

    paint.popState();
}

void LFTextArea::onFocusChanged(bool focused) {
    (void)focused;
    markDirty();
}
