#ifndef LEAF_INDEXPAGE_H
#define LEAF_INDEXPAGE_H

#include "view/base/LFPage.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class LFButton;
class LFLinear;
class LFText;

class IndexPage final : public LFPage {
public:
    using Ptr = std::shared_ptr<IndexPage>;
    using Action = std::function<void()>;

    static Ptr create();

    void addEntry(const std::string& labelKey, Action action);
    void onAppear() override;

private:
    IndexPage() = default;

    void build();
    void refreshTexts();

    std::shared_ptr<LFLinear> m_content;
    std::shared_ptr<LFText> m_title;
    std::vector<std::pair<std::string, std::shared_ptr<LFButton>>> m_entries;
};

#endif // LEAF_INDEXPAGE_H
