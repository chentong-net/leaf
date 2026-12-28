#include "text/LFTextWrapRules.h"

#include <utility>

namespace {

void hashValue(uint64_t& hash, uint64_t value) noexcept {
    hash ^= value + 0x9E3779B97F4A7C15ULL + (hash << 6) + (hash >> 2);
}

} // namespace

bool LFTextWrapRules::addRule(std::shared_ptr<const LFTextWrap> rule) {
    if (!rule || rule.get() == this || m_rules.size() >= kMaximumRuleCount) {
        return false;
    }
    m_rules.push_back(std::move(rule));
    ++m_revision;
    return true;
}

void LFTextWrapRules::clearRules() noexcept {
    if (m_rules.empty()) return;
    m_rules.clear();
    ++m_revision;
}

void LFTextWrapRules::setFallbackDecision(LFTextWrapDecision decision) noexcept {
    if (m_fallback == decision) return;
    m_fallback = decision;
    ++m_revision;
}

LFTextWrapDecision LFTextWrapRules::canWrap(
        const LFTextWrapContext& context) const noexcept {
    return evaluate(context, 0);
}

LFTextWrapDecision LFTextWrapRules::evaluate(
        const LFTextWrapContext& context,
        size_t depth) const noexcept {
    if (depth >= kMaximumNestingDepth) {
        return LFTextWrapDecision::Pass;
    }

    bool allowed = false;
    for (const auto& rule : m_rules) {
        LFTextWrapDecision decision = LFTextWrapDecision::Pass;
        if (const auto* nested = dynamic_cast<const LFTextWrapRules*>(rule.get())) {
            decision = nested->evaluate(context, depth + 1);
        } else if (rule) {
            const LFTextWrapDecision raw = rule->canWrap(context);
            if (raw == LFTextWrapDecision::Allow ||
                raw == LFTextWrapDecision::Deny) {
                decision = raw;
            }
        }
        if (decision == LFTextWrapDecision::Deny) {
            return LFTextWrapDecision::Deny;
        }
        if (decision == LFTextWrapDecision::Allow) {
            allowed = true;
        }
    }
    return allowed ? LFTextWrapDecision::Allow : m_fallback;
}

uint64_t LFTextWrapRules::revision() const noexcept {
    uint64_t hash = m_revision;
    for (const auto& rule : m_rules) {
        hashValue(hash, reinterpret_cast<uintptr_t>(rule.get()));
        if (rule) hashValue(hash, rule->revision());
    }
    hashValue(hash, static_cast<uint64_t>(m_fallback));
    return hash;
}
