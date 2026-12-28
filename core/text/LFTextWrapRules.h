#ifndef LEAF_LFTEXTWRAPRULES_H
#define LEAF_LFTEXTWRAPRULES_H

#include "text/LFTextWrap.h"

#include <memory>
#include <vector>

/**
 * 可嵌套的文字换行规则集合。
 *
 * Deny 优先于 Allow；没有任何规则明确允许时返回 fallback。集合达到规则数量
 * 上限后拒绝继续添加，嵌套集合在聚合时限制递归深度。
 */
class LFTextWrapRules final : public LFTextWrap {
public:
    static constexpr size_t kMaximumRuleCount = 256;
    static constexpr size_t kMaximumNestingDepth = 64;

    bool addRule(std::shared_ptr<const LFTextWrap> rule);
    void clearRules() noexcept;
    void setFallbackDecision(LFTextWrapDecision decision) noexcept;

    LFTextWrapDecision canWrap(
            const LFTextWrapContext& context) const noexcept override;
    uint64_t revision() const noexcept override;

    size_t ruleCount() const noexcept { return m_rules.size(); }

private:
    LFTextWrapDecision evaluate(
            const LFTextWrapContext& context,
            size_t depth) const noexcept;

    std::vector<std::shared_ptr<const LFTextWrap>> m_rules;
    LFTextWrapDecision m_fallback = LFTextWrapDecision::Pass;
    uint64_t m_revision = 1;
};

#endif // LEAF_LFTEXTWRAPRULES_H
