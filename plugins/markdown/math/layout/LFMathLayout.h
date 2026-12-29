//
// 数学公式盒式布局。
//

#ifndef LEAF_LFMATHLAYOUT_H
#define LEAF_LFMATHLAYOUT_H

#include "../model/LFMathModel.h"

#include <cstddef>

/** 公式布局所需的外部参数；颜色由视图层持有，不参与几何缓存。 */
struct LFMathLayoutOptions {
    float fontSize = 16.0f;
    LFMathStyle style = LFMathStyle::Text;
    float maxWidth = 0.0f; // <= 0 表示按内容自然宽度布局。
};

/**
 * 将数学 AST 转换为与绘制无关的布局结果。
 *
 * 所有外部尺寸使用逻辑像素；内部先按字体单位计算，再按字号缩放。布局过程
 * 不读取主题颜色、不创建 UI 节点，也不访问任何渲染后端。
 */
class LFMathLayoutBuilder {
public:
    static LFMathLayout build(const LFMathExpressionPtr& root,
                              const LFMathLayoutOptions& options);
};

#endif // LEAF_LFMATHLAYOUT_H
