//
// 将数学布局结果组合为 Leaf 上层组件的内部节点。
//

#ifndef LEAF_LFMATHNODE_H
#define LEAF_LFMATHNODE_H

#include "../model/LFMathModel.h"
#include "view/layout/LFBox.h"

#include <cstdint>
#include <memory>
#include <string>

/**
 * Markdown 插件内部使用的公式显示节点。
 *
 * LFMathNode 继承 LFBox 只为了获得自定义测量和数学基线入口；它本身不重写
 * 绘制函数。可见的字形和规则线全部由 LFText、LFBox 子节点表达。
 */
class LFMathNode final : public LFBox {
public:
    using Ptr = std::shared_ptr<LFMathNode>;

    static Ptr create(const std::string& expression,
                      float fontSize,
                      uint32_t color,
                      LFMathStyle style,
                      float maxWidth = 0.0f);

    float getMathAscent() const { return m_ascent; }
    float getMathDescent() const { return m_descent; }
    float getMathWidth() const { return m_width; }

private:
    LFMathNode(const LFMathLayout& layout, uint32_t color);

    float m_width = 0.0f;
    float m_ascent = 0.0f;
    float m_descent = 0.0f;
};

#endif // LEAF_LFMATHNODE_H
