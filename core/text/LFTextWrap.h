#ifndef LEAF_LFTEXTWRAP_H
#define LEAF_LFTEXTWRAP_H

#include <cstddef>
#include <cstdint>
#include <string_view>

struct LFTextWrapContext {
    std::string_view text;
    std::string_view previous;
    std::string_view next;
    size_t boundary = 0;
    size_t previousBegin = 0;
    size_t previousEnd = 0;
    size_t nextBegin = 0;
    size_t nextEnd = 0;
};

enum class LFTextWrapDecision {
    Pass,
    Allow,
    Deny
};

/**
 * 判断相邻完整字素之间能否成为自动换行候选。
 *
 * canWrap 只决定断点是否允许，最终是否放得下仍由文字布局器根据字体宽度判断。
 * 实现必须确定性、线程安全，且不得抛异常。
 */
class LFTextWrap {
public:
    virtual ~LFTextWrap();

    virtual LFTextWrapDecision canWrap(
            const LFTextWrapContext& context) const noexcept = 0;

    /** 规则内容变化时返回新版本；不可变自定义规则可以保持默认值 0。 */
    virtual uint64_t revision() const noexcept { return 0; }
};

#endif // LEAF_LFTEXTWRAP_H
