//
// Markdown LaTeX 数学模块的数据模型。
//

#ifndef LEAF_LFMATHMODEL_H
#define LEAF_LFMATHMODEL_H

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

/** TeX 数学排版中影响字号、间距和上下标位置的四种样式。 */
enum class LFMathStyle {
    Display,
    Text,
    Script,
    ScriptScript
};

/** 数学字母显式选择的字形族。普通模式按 TeX 规则选择斜体变量或正体符号。 */
enum class LFMathVariant {
    Normal,
    Roman,
    Bold,
    Italic,
    BoldItalic,
    DoubleStruck,
    Script,
    Fraktur,
    SansSerif,
    Monospace
};

enum class LFMathExpressionType {
    Row,
    Symbol,
    OperatorName,
    Space,
    Style,
    Fraction,
    Sqrt,
    Scripts,
    Limits,
    Delimited,
    Matrix,
    Accent,
    Overline,
    Underline,
    Text
};

struct LFMathExpression;
using LFMathExpressionPtr = std::shared_ptr<const LFMathExpression>;

/** 数学语法树节点。字段按节点类型使用，避免为每种原子定义独立对象。 */
struct LFMathExpression {
    LFMathExpressionType type = LFMathExpressionType::Row;
    std::string text;
    std::string accent;
    std::string leftDelimiter;
    std::string rightDelimiter;
    uint32_t codepoint = 0;
    uint32_t role = 0;
    LFMathVariant variant = LFMathVariant::Normal;
    LFMathStyle style = LFMathStyle::Text;
    bool forceStyle = false;
    bool limits = false;
    float spaceEm = 0.0f;
    std::vector<LFMathExpressionPtr> children;
    LFMathExpressionPtr numerator;
    LFMathExpressionPtr denominator;
    LFMathExpressionPtr radicand;
    LFMathExpressionPtr superscript;
    LFMathExpressionPtr subscript;
    std::vector<std::vector<LFMathExpressionPtr>> rows;
};

enum class LFMathRole : uint32_t {
    Ordinary,
    Operator,
    Binary,
    Relation,
    Open,
    Close,
    Punctuation,
    Inner
};

enum class LFMathItemType {
    Glyph,
    GlyphRun,
    Rule,
    Text
};

/** 布局后的一个绘制项。坐标为相对公式左上角的逻辑像素，y 表示基线或规则顶边。 */
struct LFMathItem {
    LFMathItemType type = LFMathItemType::Glyph;
    std::string text;
    uint32_t codepoint = 0;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    float fontSize = 16.0f;
    float mathAscent = 0.0f;
    bool mathFont = true;
};

/** 布局器不可变输出。ascent/descent 相对数学基线，height = ascent + descent。 */
struct LFMathLayout {
    float width = 0.0f;
    float ascent = 0.0f;
    float descent = 0.0f;
    std::vector<LFMathItem> items;
};

/** 数学解析结果；失败时保留错误位置，由 Markdown 层回退到源码。 */
struct LFMathParseResult {
    LFMathExpressionPtr root;
    size_t errorOffset = 0;
    std::string error;

    bool ok() const { return root != nullptr && error.empty(); }
};

#endif // LEAF_LFMATHMODEL_H
