#ifndef LEAF_INDEXPAGE_H
#define LEAF_INDEXPAGE_H

#include "view/base/LFPage.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

class LFButton;
class LFBox;
class LFLinear;
class LFText;

class IndexPage final : public LFPage {
public:
    using Ptr = std::shared_ptr<IndexPage>;
    using Action = std::function<void()>;

    static Ptr create();

    void addEntry(
            const std::string& labelKey,
            const std::string& descriptionKey,
            const std::string& iconPath,
            Action action,
            bool featured = false);
    void onAppear() override;

private:
    IndexPage() = default;

    void build();
    void refreshTexts();

    struct EntryView {
        std::string labelKey;
        std::string descriptionKey;
        std::shared_ptr<LFText> label;
        std::shared_ptr<LFText> description;
    };

    std::shared_ptr<LFLinear> m_content;
    std::shared_ptr<LFLinear> m_entriesHost;
    std::shared_ptr<LFText> m_title;
    std::shared_ptr<LFText> m_subtitle;
    std::shared_ptr<LFText> m_footerCount;
    std::vector<EntryView> m_entries;
};

#endif // LEAF_INDEXPAGE_H
