#include "LFMarkdownComposer.h"

#include "LFEngine.h"
#include "view/base/LFRichText.h"
#include "view/base/LFImage.h"
#include "view/base/LFText.h"
#include "math/node/LFMathNode.h"
#include "view/layout/LFBox.h"
#include "text/LFTextLayout.h"
#include "text/LFTextWrap.h"
#include "text/LFTextWrapRules.h"

#include <algorithm>
#include <functional>
#include <string>
#include <string_view>

namespace {

constexpr std::string_view kIdeographicComma = "\xE3\x80\x81";
constexpr float kNominalLineHeight = 1.2f;
constexpr float kInlineCodeFontScale = 0.92f;
constexpr float kInlineCodePaddingX = 4.0f;
constexpr float kInlineCodePaddingY = 1.0f;
constexpr float kInlineCodeCornerRadius = 3.0f;
constexpr char kEmptyLinkAction[] = "\x1Fleaf-markdown-empty-link";

bool endsWithIdeographicComma(const std::string& text) {
    return text.size() >= kIdeographicComma.size() &&
           text.compare(
               text.size() - kIdeographicComma.size(),
               kIdeographicComma.size(),
               kIdeographicComma
           ) == 0;
}

size_t visibleCharacters(const std::string& text) {
    size_t count = 0;
    for (unsigned char value : text) {
        if ((value & 0xC0) != 0x80) ++count;
    }
    return count;
}

std::string expandTabs(std::string_view text, int tabWidth = 4) {
    std::string result;
    result.reserve(text.size());
    int column = 0;
    for (char value : text) {
        if (value == '\t') {
            const int spaces = tabWidth - (column % tabWidth);
            result.append(static_cast<size_t>(spaces), ' ');
            column += spaces;
        } else {
            result.push_back(value);
            if (value == '\n' || value == '\r') {
                column = 0;
            } else if ((static_cast<unsigned char>(value) & 0xC0) != 0x80) {
                ++column;
            }
        }
    }
    return result;
}

bool containsImage(const std::vector<LFMarkdownInline>& inlines) {
    for (const LFMarkdownInline& value : inlines) {
        if (value.type == LFMarkdownInlineType::Image ||
            containsImage(value.children)) {
            return true;
        }
    }
    return false;
}

bool containsMath(const std::vector<LFMarkdownInline>& inlines) {
    for (const LFMarkdownInline& value : inlines) {
        if (value.type == LFMarkdownInlineType::Math || containsMath(value.children)) {
            return true;
        }
    }
    return false;
}

std::vector<std::string> flexibleTextTokens(
        std::string_view text,
        const std::shared_ptr<const LFTextWrap>& rules) {
    if (rules) {
        std::vector<std::pair<size_t, size_t>> graphemes;
        for (size_t begin = 0; begin < text.size();) {
            size_t end = LFNextGraphemeBoundary(text, begin);
            if (end <= begin) end = begin + 1;
            graphemes.emplace_back(begin, end);
            begin = end;
        }

        std::vector<std::string> tokens;
        size_t tokenBegin = 0;
        for (size_t index = 0; index + 1 < graphemes.size(); ++index) {
            const auto [previousBegin, previousEnd] = graphemes[index];
            const auto [nextBegin, nextEnd] = graphemes[index + 1];
            const LFTextWrapContext context{
                text,
                text.substr(previousBegin, previousEnd - previousBegin),
                text.substr(nextBegin, nextEnd - nextBegin),
                nextBegin,
                previousBegin,
                previousEnd,
                nextBegin,
                nextEnd
            };
            if (rules->canWrap(context) == LFTextWrapDecision::Allow) {
                tokens.emplace_back(text.substr(tokenBegin, nextBegin - tokenBegin));
                tokenBegin = nextBegin;
            }
        }
        if (tokenBegin < text.size()) {
            tokens.emplace_back(text.substr(tokenBegin));
        }
        return tokens;
    }

    std::vector<std::string> tokens;
    std::string current;
    size_t begin = 0;
    while (begin < text.size()) {
        size_t end = LFNextGraphemeBoundary(text, begin);
        if (end <= begin) end = begin + 1;
        const std::string_view grapheme = text.substr(begin, end - begin);
        const unsigned char first = static_cast<unsigned char>(grapheme.front());
        if (grapheme.size() == 1 &&
            (grapheme.front() == ' ' || grapheme.front() == '\t')) {
            current.append(grapheme);
        } else if (first >= 0x80) {
            if (!current.empty()) {
                tokens.push_back(std::move(current));
                current.clear();
            }
            tokens.emplace_back(grapheme);
        } else {
            current.append(grapheme);
        }
        begin = end;
    }
    if (!current.empty()) tokens.push_back(std::move(current));
    return tokens;
}

void appendBlock(const std::shared_ptr<LFLinear>& parent,
                 const LFNode::Ptr& child,
                 float spacing) {
    if (!parent || !child) return;
    child->setMargin(LFLayoutEdge::Bottom, spacing);
    parent->addChild(child);
}

} // namespace

LFMarkdownComposer::LFMarkdownComposer(
        const LFMarkdownTheme& theme,
        const LFMarkdownLinkCallback& onLinkTap)
    : m_theme(theme)
    , m_onLinkTap(onLinkTap) {
    auto rules = std::make_shared<LFTextWrapRules>();
    rules->setFallbackDecision(LFTextWrapDecision::Allow);
    m_wrapRules = std::move(rules);
}

std::shared_ptr<LFLinear> LFMarkdownComposer::compose(
        const LFMarkdownDocument& document) const {
    auto root = LFLinear::createVertical();
    root->matchParentWidth();
    root->wrapContentHeight();
    root->setPadding(LFLayoutEdge::All, m_theme.contentPadding);

    composeBlocks(document.blocks, root, m_theme.blockSpacing);
    return root;
}

void LFMarkdownComposer::composeBlocks(
        const std::vector<LFMarkdownBlock>& blocks,
        const std::shared_ptr<LFLinear>& parent,
        float defaultGap) const {
    for (size_t index = 0; index < blocks.size(); ++index) {
        const LFMarkdownBlock* next =
            index + 1 < blocks.size() ? &blocks[index + 1] : nullptr;
        composeBlock(
            blocks[index],
            parent,
            spacingAfterBlock(blocks[index], next, defaultGap)
        );
    }
}

void LFMarkdownComposer::composeBlock(
        const LFMarkdownBlock& block,
        const std::shared_ptr<LFLinear>& parent,
        float blockGap) const {
    switch (block.type) {
        case LFMarkdownBlockType::Paragraph:
            composeParagraph(block, parent, blockGap);
            break;
        case LFMarkdownBlockType::Heading:
            composeHeading(block, parent);
            break;
        case LFMarkdownBlockType::Quote:
            composeQuote(block, parent, blockGap);
            break;
        case LFMarkdownBlockType::UnorderedList:
        case LFMarkdownBlockType::OrderedList:
            composeList(block, parent, blockGap);
            break;
        case LFMarkdownBlockType::CodeBlock:
            composeCodeBlock(block, parent, blockGap);
            break;
        case LFMarkdownBlockType::ThematicBreak:
            composeThematicBreak(parent, blockGap);
            break;
        case LFMarkdownBlockType::Table:
            composeTable(block, parent, blockGap);
            break;
        case LFMarkdownBlockType::DisplayMath:
            composeDisplayMath(block, parent, blockGap);
            break;
        case LFMarkdownBlockType::ListItem:
            break;
    }
}

void LFMarkdownComposer::composeParagraph(
        const LFMarkdownBlock& block,
        const std::shared_ptr<LFLinear>& parent,
        float bottomSpacing) const {
    const LFMarkdownInline* standaloneImage = nullptr;
    bool hasOtherContent = false;
    for (const LFMarkdownInline& value : block.inlines) {
        if (value.type == LFMarkdownInlineType::Image && !standaloneImage) {
            standaloneImage = &value;
            continue;
        }
        if (value.type == LFMarkdownInlineType::Text &&
            value.text.find_first_not_of(" \t\n") == std::string::npos) {
            continue;
        }
        hasOtherContent = true;
        break;
    }
    if (standaloneImage && !hasOtherContent) {
        composeImageBlock(*standaloneImage, parent);
        return;
    }

    appendBlock(
        parent,
        composeInlineFlow(block.inlines, m_theme.bodyFontSize, m_theme.textColor),
        bottomSpacing
    );
}

void LFMarkdownComposer::composeHeading(
        const LFMarkdownBlock& block,
        const std::shared_ptr<LFLinear>& parent) const {
    const int index = std::clamp(block.level - 1, 0, 5);
    const float fontSize = m_theme.headingFontSizes[static_cast<size_t>(index)];
    if (containsMath(block.inlines)) {
        auto flow = composeFlexibleInlineFlow(
                block.inlines, fontSize, m_theme.headingColor,
                LFMarkdownTextAlign::Left, LFFontWeight::SemiBold, 1.25f);
        appendBlock(parent, flow, m_theme.headingSpacing);
        return;
    }
    auto text = std::make_shared<LFText>();
    text->matchParentWidth();
    text->wrapContentHeight();
    text->setFontFamily(m_theme.fontFamily);
    text->setFontSize(fontSize);
    text->setFontWeight(LFFontWeight::SemiBold);
    text->setLineHeight(1.25f);
    text->setTextColor(m_theme.headingColor);
    text->setText(flattenInline(block.inlines));
    text->setWrapRules(m_wrapRules);
    appendBlock(parent, text, m_theme.headingSpacing);
}

void LFMarkdownComposer::composeQuote(
        const LFMarkdownBlock& block,
        const std::shared_ptr<LFLinear>& parent,
        float blockGap) const {
    auto row = LFLinear::createHorizontal();
    row->matchParentWidth();
    row->wrapContentHeight();
    row->setGravity(LFAlignment::Start, LFAlignment::Stretch);

    auto bar = LFBox::create();
    bar->setWidth(m_theme.quoteBarWidth);
    bar->setMinHeight(1.0f);
    bar->setBackgroundColor(m_theme.quoteBarColor);
    row->addChild(bar);

    auto content = LFLinear::createVertical();
    content->setFlexGrow(1.0f);
    content->setFlexShrink(1.0f);
    content->wrapContentHeight();
    content->setPadding(LFLayoutEdge::Left, m_theme.quoteHorizontalPadding);
    content->setPadding(LFLayoutEdge::Right, m_theme.quoteHorizontalPadding);
    content->setPadding(LFLayoutEdge::Top, m_theme.quoteVerticalPadding);
    content->setPadding(LFLayoutEdge::Bottom, m_theme.quoteVerticalPadding);
    content->setBackgroundColor(m_theme.quoteBackgroundColor);
    composeBlocks(block.children, content, m_theme.quoteBlockSpacing);
    row->addChild(content);

    appendBlock(parent, row, blockGap);
}

void LFMarkdownComposer::composeList(
        const LFMarkdownBlock& block,
        const std::shared_ptr<LFLinear>& parent,
        float bottomSpacing) const {
    auto list = LFLinear::createVertical();
    list->matchParentWidth();
    list->wrapContentHeight();

    for (size_t index = 0; index < block.children.size(); ++index) {
        const LFMarkdownBlock& item = block.children[index];
        auto row = LFLinear::createHorizontal();
        row->matchParentWidth();
        row->wrapContentHeight();
        row->setGravity(LFAlignment::Start, LFAlignment::Baseline);
        row->setSpacing(m_theme.listMarkerGap);

        auto marker = std::make_shared<LFText>();
        marker->setWidth(m_theme.listMarkerWidth);
        marker->wrapContentHeight();
        marker->setFontFamily(m_theme.fontFamily);
        marker->setFontSize(m_theme.bodyFontSize);
        marker->setLineHeight(m_theme.lineHeight);
        marker->setTextColor(m_theme.textColor);
        if (block.type == LFMarkdownBlockType::OrderedList) {
            marker->setTextHAlign(LFTextHAlign::Right);
            marker->setText(
                std::to_string(block.start + static_cast<int>(index)) + "."
            );
        } else {
            marker->setTextHAlign(LFTextHAlign::Center);
            marker->setText("\u2022");
        }
        row->addChild(marker);

        auto content = LFLinear::createVertical();
        content->setFlexGrow(1.0f);
        content->setFlexShrink(1.0f);
        content->wrapContentHeight();
        composeBlocks(item.children, content, m_theme.listItemSpacing);
        row->addChild(content);
        if (index + 1 < block.children.size()) {
            row->setMargin(LFLayoutEdge::Bottom, m_theme.listItemSpacing);
        }
        list->addChild(row);
    }

    appendBlock(parent, list, bottomSpacing);
}

float LFMarkdownComposer::spacingAfterBlock(
        const LFMarkdownBlock& current,
        const LFMarkdownBlock* next,
        float defaultGap) const {
    if (!next) return 0.0f;

    const bool currentIsParagraph =
        current.type == LFMarkdownBlockType::Paragraph;
    const bool currentIsList =
        current.type == LFMarkdownBlockType::UnorderedList ||
        current.type == LFMarkdownBlockType::OrderedList;
    const bool nextIsList =
        next->type == LFMarkdownBlockType::UnorderedList ||
        next->type == LFMarkdownBlockType::OrderedList;

    if (currentIsList || (currentIsParagraph && nextIsList)) {
        return m_theme.listItemSpacing;
    }
    return defaultGap;
}

void LFMarkdownComposer::composeCodeBlock(
        const LFMarkdownBlock& block,
        const std::shared_ptr<LFLinear>& parent,
        float blockGap) const {
    // 使用 Yoga 原生列布局承载自适应高度，确保子文字按扣除内边距后的实际宽度测量。
    auto box = LFLinear::createVertical();
    box->matchParentWidth();
    box->wrapContentHeight();
    box->setPadding(LFLayoutEdge::All, 12.0f);
    box->setBorderRadius(8.0f);
    box->setBackgroundColor(m_theme.codeBlockBackgroundColor);

    auto code = std::make_shared<LFText>();
    code->matchParentWidth();
    code->wrapContentHeight();
    code->setFontFamily(m_theme.codeFontFamily);
    code->setFontSize(m_theme.codeFontSize);
    code->setLineHeight(1.45f);
    code->setTextColor(m_theme.codeTextColor);
    // 围栏代码块属于原始文本，显式换行后的缩进和行尾空白均为布局内容。
    code->setPreserveWhitespace(true);
    code->setText(expandTabs(block.literal));
    code->setWrapRules(m_wrapRules);
    box->addChild(code);
    appendBlock(parent, box, blockGap);
}

void LFMarkdownComposer::composeThematicBreak(
        const std::shared_ptr<LFLinear>& parent,
        float blockGap) const {
    auto divider = LFBox::create();
    divider->matchParentWidth();
    divider->setHeight(1.0f);
    divider->setBackgroundColor(m_theme.dividerColor);
    // 上下间距由相邻块的 bottom margin 提供；仅设置 bottom，避免覆盖后形成
    // top 6、bottom blockGap 的不对称分隔线间距。
    appendBlock(parent, divider, blockGap);
}

void LFMarkdownComposer::composeTable(
        const LFMarkdownBlock& block,
        const std::shared_ptr<LFLinear>& parent,
        float blockGap) const {
    if (block.rows.empty()) return;

    size_t columnCount = block.columnAlignments.size();
    for (const LFMarkdownTableRow& row : block.rows) {
        columnCount = std::max(columnCount, row.cells.size());
    }
    if (columnCount == 0) return;

    std::vector<size_t> weights(columnCount, 1);
    for (const LFMarkdownTableRow& row : block.rows) {
        for (size_t column = 0; column < row.cells.size(); ++column) {
            weights[column] = std::max(
                weights[column],
                std::min<size_t>(
                    12,
                    visibleCharacters(flattenInline(row.cells[column].inlines))
                )
            );
        }
    }

    auto table = LFLinear::createVertical();
    table->matchParentWidth();
    table->wrapContentHeight();
    table->setSpacing(1.0f);
    table->setBorder(1.0f, m_theme.tableBorderColor);
    table->setBorderRadius(7.0f);
    table->setMasksToBounds(true);
    table->setBackgroundColor(m_theme.tableBorderColor);

    for (size_t rowIndex = 0; rowIndex < block.rows.size(); ++rowIndex) {
        const LFMarkdownTableRow& tableRow = block.rows[rowIndex];
        auto row = LFLinear::createHorizontal();
        row->matchParentWidth();
        row->wrapContentHeight();
        row->setSpacing(1.0f);
        row->setGravity(LFAlignment::Start, LFAlignment::Stretch);

        for (size_t column = 0; column < columnCount; ++column) {
            auto cell = LFBox::create();
            cell->setFlexGrow(static_cast<float>(weights[column]));
            cell->setFlexShrink(1.0f);
            cell->setFlexBasis(0.0f);
            cell->setMinHeight(m_theme.tableCellMinHeight);
            cell->setPadding(LFLayoutEdge::All, m_theme.tableCellPadding);
            cell->setBackgroundColor(
                rowIndex == 0
                    ? m_theme.tableHeaderBackgroundColor
                    : m_theme.tableBodyBackgroundColor
            );

            LFMarkdownTextAlign alignment = LFMarkdownTextAlign::Left;
            if (column < block.columnAlignments.size()) {
                alignment = block.columnAlignments[column];
            }
            if (column < tableRow.cells.size() &&
                containsMath(tableRow.cells[column].inlines)) {
                cell->addChild(composeFlexibleInlineFlow(
                        tableRow.cells[column].inlines,
                        std::max(1.0f, m_theme.bodyFontSize - 1.0f),
                        rowIndex == 0 ? m_theme.headingColor : m_theme.textColor,
                        alignment,
                        rowIndex == 0 ? LFFontWeight::SemiBold : LFFontWeight::Regular,
                        1.4f));
                row->addChild(cell);
                continue;
            }

            auto text = std::make_shared<LFText>();
            text->matchParentWidth();
            text->wrapContentHeight();
            text->setFontFamily(m_theme.fontFamily);
            text->setFontWeight(
                rowIndex == 0 ? LFFontWeight::SemiBold : LFFontWeight::Regular
            );
            text->setFontSize(std::max(1.0f, m_theme.bodyFontSize - 1.0f));
            text->setLineHeight(1.4f);
            text->setTextColor(
                rowIndex == 0 ? m_theme.headingColor : m_theme.textColor
            );

            text->setTextHAlign(
                alignment == LFMarkdownTextAlign::Center
                    ? LFTextHAlign::Center
                    : (alignment == LFMarkdownTextAlign::Right
                        ? LFTextHAlign::Right
                        : LFTextHAlign::Left)
            );

            std::string value;
            if (column < tableRow.cells.size()) {
                value = flattenInline(tableRow.cells[column].inlines);
            }
            text->setText(value.empty() ? " " : value);
            text->setWrapRules(m_wrapRules);
            cell->addChild(text);
            row->addChild(cell);
        }
        table->addChild(row);
    }

    appendBlock(parent, table, blockGap);
}

void LFMarkdownComposer::composeImageBlock(
        const LFMarkdownInline& imageValue,
        const std::shared_ptr<LFLinear>& parent) const {
    auto image = std::make_shared<LFImage>();
    image->setAlignSelf(LFAlign::FlexStart);
    image->setMaxWidth(m_theme.imageMaxWidth);
    image->setMaxHeight(m_theme.imageMaxHeight);
    image->setFit(LFImageFit::Contain);
    image->setBorderRadius(6.0f);
    image->setSrc(imageValue.destination);
    appendBlock(parent, image, m_theme.blockSpacing);
}

std::shared_ptr<LFNode> LFMarkdownComposer::composeInlineFlow(
        const std::vector<LFMarkdownInline>& inlines,
        float fontSize,
        uint32_t textColor,
        LFMarkdownTextAlign align) const {
    if (containsImage(inlines) || containsMath(inlines)) {
        return composeFlexibleInlineFlow(inlines, fontSize, textColor, align);
    }

    std::vector<LFRichTextRun> runs;
    struct Style {
        bool bold = false;
        bool italic = false;
        bool code = false;
        bool link = false;
        std::string destination;
    };

    auto append = [&](const std::string& value, const Style& style) {
        if (value.empty()) return;

        LFRichTextStyle richStyle;
        richStyle.fontFamily = style.code
                ? m_theme.codeFontFamily
                : m_theme.fontFamily;
        richStyle.fontSize = style.code
                ? std::max(1.0f, fontSize * kInlineCodeFontScale)
                : fontSize;
        richStyle.fontWeight = style.bold
                ? m_theme.boldWeight
                : LFFontWeight::Regular;
        richStyle.italic = style.italic;
        richStyle.hoverUnderline = style.link;
        richStyle.textColor = textColor;
        if (style.link) {
            richStyle.textColor = m_theme.linkColor;
        } else if (style.code) {
            richStyle.textColor = m_theme.inlineCodeTextColor;
        } else if (style.bold) {
            richStyle.textColor = m_theme.boldTextColor;
        } else if (style.italic) {
            richStyle.textColor = m_theme.italicTextColor;
        }
        if (style.code) {
            richStyle.backgroundColor = m_theme.inlineCodeBackgroundColor;
            richStyle.backgroundPaddingX = kInlineCodePaddingX;
            richStyle.backgroundPaddingY = kInlineCodePaddingY;
            richStyle.backgroundCornerRadius = kInlineCodeCornerRadius;
        }

        LFRichTextRun run;
        run.text = value;
        run.style = std::move(richStyle);
        if (style.link) {
            run.action = style.destination.empty()
                    ? std::string(kEmptyLinkAction)
                    : style.destination;
        }
        runs.push_back(std::move(run));
    };

    std::function<void(const std::vector<LFMarkdownInline>&, const Style&)> visit;
    visit = [&](const std::vector<LFMarkdownInline>& values, const Style& style) {
        for (const LFMarkdownInline& value : values) {
            Style childStyle = style;
            switch (value.type) {
                case LFMarkdownInlineType::Text:
                    append(value.text, childStyle);
                    break;
                case LFMarkdownInlineType::Bold:
                    childStyle.bold = true;
                    visit(value.children, childStyle);
                    break;
                case LFMarkdownInlineType::Italic:
                    childStyle.italic = true;
                    visit(value.children, childStyle);
                    break;
                case LFMarkdownInlineType::Code:
                    childStyle.code = true;
                    append(value.text, childStyle);
                    break;
                case LFMarkdownInlineType::Link:
                    childStyle.link = true;
                    childStyle.destination = value.destination;
                    visit(value.children, childStyle);
                    break;
                case LFMarkdownInlineType::Image:
                    break;
                case LFMarkdownInlineType::Math:
                    append("$" + value.text + "$", childStyle);
                    break;
            }
        }
    };
    visit(inlines, Style{});

    auto text = LFRichText::create(std::move(runs));
    text->matchParentWidth();
    text->wrapContentHeight();
    text->setLineHeight(m_theme.lineHeight);
    text->setWrapRules(m_wrapRules);
    text->setTextHAlign(
        align == LFMarkdownTextAlign::Center
                ? LFTextHAlign::Center
                : (align == LFMarkdownTextAlign::Right
                    ? LFTextHAlign::Right
                    : LFTextHAlign::Left)
    );
    if (m_onLinkTap) {
        const LFMarkdownLinkCallback onLinkTap = m_onLinkTap;
        text->setOnAction([onLinkTap](const std::string& action) {
            if (action == kEmptyLinkAction) {
                onLinkTap(std::string{});
            } else {
                onLinkTap(action);
            }
        });
    }
    return text;
}

std::shared_ptr<LFNode> LFMarkdownComposer::composeFlexibleInlineFlow(
        const std::vector<LFMarkdownInline>& inlines,
        float fontSize,
        uint32_t textColor,
        LFMarkdownTextAlign align,
        LFFontWeight defaultWeight,
        float lineHeightOverride) const {
    const float effectiveLineHeight = lineHeightOverride > 0.0f
            ? lineHeightOverride : m_theme.lineHeight;
    auto flow = LFLinear::createVertical();
    flow->matchParentWidth();
    flow->wrapContentHeight();
    flow->setSpacing(
        std::max(0.0f, fontSize * (effectiveLineHeight - 1.0f))
    );

    std::shared_ptr<LFLinear> row;
    const LFMarkdownLinkCallback onLinkTap = m_onLinkTap;

    auto ensureRow = [&]() {
        if (row) return;
        row = LFLinear::createHorizontal();
        row->matchParentWidth();
        row->wrapContentHeight();
        row->setFlexWrap(LFWrap::Wrap);
        row->setRowSpacing(
            std::max(
                0.0f,
                fontSize * (effectiveLineHeight - kNominalLineHeight)
            )
        );
        row->setGravity(
            align == LFMarkdownTextAlign::Center
                ? LFAlignment::Center
                : (align == LFMarkdownTextAlign::Right
                    ? LFAlignment::End
                    : LFAlignment::Start),
            LFAlignment::Baseline
        );
        flow->addChild(row);
    };

    struct Style {
        bool bold = false;
        bool italic = false;
        bool code = false;
        bool link = false;
        std::string destination;
    };

    auto appendSegment = [&](const std::string& value,
                             const Style& style,
                             bool compressTrailingSpace) {
        if (value.empty()) return;
        ensureRow();

        uint32_t color = textColor;
        if (style.link) {
            color = m_theme.linkColor;
        } else if (style.code) {
            color = m_theme.inlineCodeTextColor;
        } else if (style.bold) {
            color = m_theme.boldTextColor;
        } else if (style.italic) {
            color = m_theme.italicTextColor;
        }

        auto text = std::make_shared<LFText>();
        text->setFlexShrink(1.0f);
        text->wrapContentHeight();
        text->setFontFamily(style.code ? m_theme.codeFontFamily : m_theme.fontFamily);
        text->setFontWeight(style.bold ? m_theme.boldWeight : defaultWeight);
        text->setItalic(style.italic);
        text->setFontSize(style.code ? std::max(1.0f, fontSize * 0.92f) : fontSize);
        text->setLineHeight(effectiveLineHeight);
        text->setTextColor(color);
        std::string renderedText = value;
        if (!style.code) {
            std::string preserved;
            preserved.reserve(value.size() + 8);
            for (char character : value) {
                if (character == ' ') {
                    preserved.append("\xC2\xA0");
                } else if (character == '\t') {
                    preserved.append("\xC2\xA0\xC2\xA0\xC2\xA0\xC2\xA0");
                } else {
                    preserved.push_back(character);
                }
            }
            renderedText = std::move(preserved);
        }
        text->setText(renderedText);
        text->setWrapRules(m_wrapRules);
        if (compressTrailingSpace) {
            text->setMargin(
                LFLayoutEdge::Right,
                -fontSize * m_theme.cjkPunctuationCompression
            );
        }

        if (style.link) {
            text->setHoverUnderline(true);
            if (onLinkTap) {
                const std::string destination = style.destination;
                text->setOnTap([onLinkTap, destination](const LFPoint&) {
                    onLinkTap(destination);
                });
            }
        }

        if (style.code) {
            auto codeBox = LFBox::create();
            codeBox->setFlexShrink(1.0f);
            codeBox->wrapContentHeight();
            codeBox->setPadding(LFLayoutEdge::Horizontal, 3.0f);
            codeBox->setPadding(LFLayoutEdge::Vertical, 1.0f);
            codeBox->setMargin(LFLayoutEdge::Horizontal, 2.0f);
            codeBox->setBorderRadius(4.0f);
            codeBox->setBackgroundColor(m_theme.inlineCodeBackgroundColor);
            codeBox->addChild(text);
            row->addChild(codeBox);
        } else {
            row->addChild(text);
        }
    };

    auto appendText = [&](const std::string& value,
                          const Style& style,
                          bool compressTrailingPunctuation) {
        size_t begin = 0;
        while (begin <= value.size()) {
            const size_t end = value.find('\n', begin);
            const size_t length = end == std::string::npos
                ? value.size() - begin
                : end - begin;
            const std::string segment = value.substr(begin, length);
            if (style.code) {
                appendSegment(
                    segment,
                    style,
                    compressTrailingPunctuation &&
                        endsWithIdeographicComma(segment)
                );
            } else {
                for (const std::string& token : flexibleTextTokens(segment, m_wrapRules)) {
                    appendSegment(
                        token,
                        style,
                        compressTrailingPunctuation &&
                            endsWithIdeographicComma(token)
                    );
                }
            }
            if (end == std::string::npos) break;
            row.reset();
            begin = end + 1;
        }
    };

    std::function<void(const std::vector<LFMarkdownInline>&, const Style&)> visit;
    visit = [&](const std::vector<LFMarkdownInline>& values, const Style& style) {
        for (const LFMarkdownInline& value : values) {
            Style childStyle = style;
            switch (value.type) {
                case LFMarkdownInlineType::Text:
                    appendText(value.text, childStyle, true);
                    break;
                case LFMarkdownInlineType::Bold:
                    childStyle.bold = true;
                    visit(value.children, childStyle);
                    break;
                case LFMarkdownInlineType::Italic:
                    childStyle.italic = true;
                    visit(value.children, childStyle);
                    break;
                case LFMarkdownInlineType::Code:
                    childStyle.code = true;
                    appendText(value.text, childStyle, false);
                    break;
                case LFMarkdownInlineType::Link:
                    childStyle.link = true;
                    childStyle.destination = value.destination;
                    visit(value.children, childStyle);
                    break;
                case LFMarkdownInlineType::Image: {
                    ensureRow();
                    auto image = std::make_shared<LFImage>();
                    image->setMaxWidth(m_theme.inlineImageWidth);
                    image->setMaxHeight(m_theme.inlineImageHeight);
                    image->setFit(LFImageFit::Contain);
                    image->setSrc(value.destination);
                    row->addChild(image);
                    break;
                }
                case LFMarkdownInlineType::Math: {
                    ensureRow();
                    const float windowWidth = LFEngine::getInstance().getWindowWidth();
                    const float maxFormulaWidth = windowWidth > 1.0f
                            ? std::max(24.0f,
                                       windowWidth - m_theme.contentPadding * 2.0f)
                            : 0.0f;
                    auto math = LFMathNode::create(
                            value.text,
                            fontSize,
                            textColor,
                            value.display ? LFMathStyle::Display : LFMathStyle::Text,
                            maxFormulaWidth);
                    if (math) {
                        row->addChild(math);
                    } else {
                        appendSegment(
                                value.display ? "$$" + value.text + "$$" : "$" + value.text + "$",
                                childStyle,
                                false);
                    }
                    break;
                }
            }
        }
    };

    visit(inlines, Style{});
    return flow;
}

std::string LFMarkdownComposer::flattenInline(
        const std::vector<LFMarkdownInline>& inlines) const {
    std::string result;
    for (const LFMarkdownInline& value : inlines) {
        switch (value.type) {
            case LFMarkdownInlineType::Text:
            case LFMarkdownInlineType::Code:
                result += value.text;
                break;
            case LFMarkdownInlineType::Image:
                if (!result.empty()) result.push_back(' ');
                result += flattenInline(value.children);
                break;
            case LFMarkdownInlineType::Math:
                if (!result.empty()) result.push_back(' ');
                result += "$" + value.text + "$";
                break;
            case LFMarkdownInlineType::Bold:
            case LFMarkdownInlineType::Italic:
            case LFMarkdownInlineType::Link:
                result += flattenInline(value.children);
                break;
        }
    }
    return result;
}

void LFMarkdownComposer::composeDisplayMath(
        const LFMarkdownBlock& block,
        const std::shared_ptr<LFLinear>& parent,
        float blockGap) const {
    const float windowWidth = LFEngine::getInstance().getWindowWidth();
    const float maxFormulaWidth = windowWidth > 1.0f
            ? std::max(24.0f,
                       windowWidth - m_theme.contentPadding * 2.0f)
            : 0.0f;
    LFMathNode::Ptr math = LFMathNode::create(
            block.literal,
            m_theme.bodyFontSize,
            m_theme.textColor,
            LFMathStyle::Display,
            maxFormulaWidth);
    if (math) {
        math->setAlignSelf(LFAlign::Center);
        appendBlock(parent, math, blockGap);
        return;
    }
    auto fallback = std::make_shared<LFText>();
    fallback->matchParentWidth();
    fallback->wrapContentHeight();
    fallback->setFontFamily(m_theme.fontFamily);
    fallback->setFontSize(m_theme.bodyFontSize);
    fallback->setLineHeight(m_theme.lineHeight);
    fallback->setTextColor(m_theme.textColor);
    fallback->setText("$$" + block.literal + "$$");
    fallback->setWrapRules(m_wrapRules);
    appendBlock(parent, fallback, blockGap);
}
