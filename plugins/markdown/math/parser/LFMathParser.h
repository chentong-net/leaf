//
// LaTeX 数学语法解析器。
//

#ifndef LEAF_LFMATHPARSER_H
#define LEAF_LFMATHPARSER_H

#include "../model/LFMathModel.h"

#include <string>
#include <string_view>

/**
 * 将一段数学模式 LaTeX 源码解析为不可变语法树。
 *
 * 解析器只处理数学语法，不认识 Markdown 定界符、颜色和屏幕宽度。任何语法
 * 错误都会通过 LFMathParseResult 返回并保留位置，由上层决定源码回退。
 */
class LFMathParser {
public:
    static LFMathParseResult parse(std::string_view source);
};

#endif // LEAF_LFMATHAPARSER_H
