#include "ComponentLab.h"
#include "LFI18n.h"
#include "LFEngine.h"
#include "MarkdownApp.h"
#include "ProfilePage.h"
#include "ReaderApp.h"
#include "view/base/LFPage.h"
#include "view/base/LFText.h"
#include "view/layout/LFBox.h"
#include "view/layout/LFLinear.h"
#include "view/wrapped/LFButton.h"
#include "view/wrapped/LFScrollView.h"

#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
#include "MobileAgentClientApp.h"
#elif defined(LEAF_PLATFORM_MACOS)
#include "MacOSAgentClientApp.h"
#else
#include "AgentClient.h"
#endif

#if defined(LEAF_PLATFORM_MACOS)
void cmdArgs(int argc, char** argv) {
    agent_client::MacOSAgentClientApp::initializeFromCommandLine(argc, argv);
}
#endif

namespace {

LFPage::Ptr wrapExampleRoot(
        const LFNode::Ptr& root,
        uint32_t background) {
    if (auto page = std::dynamic_pointer_cast<LFPage>(root)) {
        return page;
    }
    auto page = LFPage::create();
    page->setBackgroundColor(background);
    if (root) page->addChild(root);
    return page;
}

std::shared_ptr<LFPage>& cachedKodaPage() {
    static std::shared_ptr<LFPage> page;
    return page;
}

void openKoda(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    if (auto page = cachedKodaPage()) {
        navigator->push(page, true);
        return;
    }

#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
    struct PendingPage {
        std::weak_ptr<LFNavigator> navigator;
        std::weak_ptr<LFPage> loadingPage;
    };

    auto pending = std::make_shared<PendingPage>();
    pending->navigator = navigator;
    static auto app = agent_client::MobileAgentClientApp::create();
    LFNode::Ptr loadingRoot = app->start(
            [pending](LFNode::Ptr root) {
                auto page = std::dynamic_pointer_cast<LFPage>(root);
                if (!page) {
                    page = wrapExampleRoot(root, 0xFFFFFFFF);
                }
                cachedKodaPage() = page;
                LFEngine::getInstance().addFrameTask([pending]() {
                    auto navigator = pending->navigator.lock();
                    auto loadingPage = pending->loadingPage.lock();
                    if (!navigator || !loadingPage ||
                        navigator->getCurrentPage() != loadingPage) {
                        return false;
                    }
                    if (navigator->isTransitioning()) return true;
                    if (auto page = cachedKodaPage()) {
                        navigator->replace(page);
                    }
                    return false;
                });
            });
    auto loadingPage = std::dynamic_pointer_cast<LFPage>(loadingRoot);
    if (!loadingPage) {
        loadingPage = wrapExampleRoot(loadingRoot, 0xFFFFFFFF);
    }
    pending->loadingPage = loadingPage;
    navigator->push(loadingPage, true);
#else
    static auto app = agent_client::AgentClientApp::create();
    auto root = app->start();
    auto page = std::dynamic_pointer_cast<LFPage>(root);
    if (!page) page = wrapExampleRoot(root, 0xFFFFFFFF);
    cachedKodaPage() = page;
    navigator->push(page, true);
#endif
}

void openComponentLab(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    static auto app = ComponentLab::create();
    navigator->push(
            wrapExampleRoot(app->start(), 0xFFF5F7FB),
            true);
}

void openReader(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    static auto app = ReaderApp::create();
    navigator->push(
            wrapExampleRoot(app->start(), 0xFFF0F0F0),
            true);
}

void openMarkdown(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    static auto app = MarkdownApp::create();
    navigator->push(
            wrapExampleRoot(app->start(), 0xFFF8FAFC),
            true);
}

void openDeveloper(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    navigator->push(ProfilePage::create(), true);
}

class ExampleEntryPage final : public LFPage {
public:
    static std::shared_ptr<ExampleEntryPage> create(
            const std::shared_ptr<LFNavigator>& navigator) {
        std::shared_ptr<ExampleEntryPage> page(
                new ExampleEntryPage());
        page->build(navigator);
        return page;
    }

    void onAppear() override {
        refreshTexts();
    }

private:
    ExampleEntryPage() = default;

    std::shared_ptr<LFButton> addEntry(
            const std::string& key,
            std::function<void()> action) {
        auto button = LFButton::create();
        button->matchParentWidth();
        button->setHeight(62.0f);
        button->setBackgroundColor(LFButtonState::Normal, 0xFFFFFFFF);
        button->setBackgroundColor(LFButtonState::Pressed, 0xFFE4E4E7);
        button->setTextColor(0xFF18181B);
        button->setBorder(1.0f, 0xFFD4D4D8);
        button->setBorderRadius(14.0f);
        button->setFontSize(17.0f);
        button->setFontWeight(LFFontWeight::Medium);
        button->setOnClick(
                [action = std::move(action)](LFButton*) { action(); });
        m_content->addChild(button);
        m_buttons.emplace_back(key, std::move(button));
        return m_buttons.back().second;
    }

    void build(const std::shared_ptr<LFNavigator>& navigator) {
        setBackgroundColor(0xFFF5F7FB);

        auto scroll = LFScrollView::createVertical();
        scroll->matchParentWidth();
        scroll->matchParentHeight();
        scroll->setBackgroundColor(0xFFF5F7FB);
        addChild(scroll);

        m_content = LFLinear::createVertical();
        m_content->setWidthPercent(100.0f);
        m_content->setMaxWidth(560.0f);
        m_content->setAlignSelf(LFAlign::Center);
        m_content->wrapContentHeight();
        m_content->setPadding(LFLayoutEdge::Horizontal, 22.0f);
        m_content->setPadding(LFLayoutEdge::Top, 28.0f);
        m_content->setPadding(LFLayoutEdge::Bottom, 28.0f);
        m_content->setSpacing(12.0f);
        scroll->addChild(m_content);

        m_title = std::make_shared<LFText>();
        m_title->matchParentWidth();
        m_title->wrapContentHeight();
        m_title->setFontSize(27.0f);
        m_title->setFontWeight(LFFontWeight::SemiBold);
        m_title->setTextColor(0xFF18181B);
        m_title->setMargin(LFLayoutEdge::Bottom, 10.0f);
        m_content->addChild(m_title);

        std::weak_ptr<LFNavigator> weakNavigator = navigator;
#if !defined(LEAF_PLATFORM_WEB)
        addEntry("examples.entry.koda", [weakNavigator]() {
            openKoda(weakNavigator.lock());
        });
#endif
        addEntry("examples.entry.components", [weakNavigator]() {
            openComponentLab(weakNavigator.lock());
        });
        addEntry("examples.entry.reader", [weakNavigator]() {
            openReader(weakNavigator.lock());
        });
        addEntry("examples.entry.markdown", [weakNavigator]() {
            openMarkdown(weakNavigator.lock());
        });
        addEntry("examples.entry.developer", [weakNavigator]() {
            openDeveloper(weakNavigator.lock());
        });

        std::weak_ptr<LFNode> weakSelf = weak_from_this();
        LFI18n::initialize([weakSelf](bool ready) {
            if (!ready) return;
            if (auto self = std::dynamic_pointer_cast<ExampleEntryPage>(
                        weakSelf.lock())) {
                self->refreshTexts();
            }
        });
        refreshTexts();
    }

    void refreshTexts() {
        if (!LFI18n::isReady()) return;
        m_title->setText(LFI18n::get("examples.title"));
        for (auto& [key, button] : m_buttons) {
            button->setText(LFI18n::get(key));
        }
    }

    std::shared_ptr<LFLinear> m_content;
    std::shared_ptr<LFText> m_title;
    std::vector<std::pair<std::string, std::shared_ptr<LFButton>>> m_buttons;
};

class ExampleShowcase {
public:
    LFNode::Ptr start() {
        if (!m_navigator) {
            m_navigator = LFNavigator::create();
            m_navigator->push(
                    ExampleEntryPage::create(m_navigator),
                    false);
        }
        return m_navigator;
    }

private:
    std::shared_ptr<LFNavigator> m_navigator;
};

} // namespace

LFNode::Ptr createAppRoot() {
    static auto showcase = std::make_shared<ExampleShowcase>();
    return showcase->start();
}
