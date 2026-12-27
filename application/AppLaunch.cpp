#include "ComponentLab.h"
#include "IndexPage.h"
#include "LFEngine.h"
#include "MarkdownApp.h"
#include "ProfilePage.h"
#include "ReaderApp.h"
#include "view/base/LFPage.h"

#include <functional>
#include <memory>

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

void openKoda(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;

#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
    struct PendingPage {
        std::weak_ptr<LFNavigator> navigator;
        std::weak_ptr<LFPage> loadingPage;
    };

    auto pending = std::make_shared<PendingPage>();
    pending->navigator = navigator;
    auto app = agent_client::MobileAgentClientApp::create();
    LFNode::Ptr loadingRoot = app->start(
            [pending, app](LFNode::Ptr root) {
                auto page = std::dynamic_pointer_cast<LFPage>(root);
                if (!page) {
                    page = wrapExampleRoot(root, 0xFFFFFFFF);
                }
                (void)app;
                LFEngine::getInstance().addFrameTask([pending, page]() {
                    auto navigator = pending->navigator.lock();
                    auto loadingPage = pending->loadingPage.lock();
                    if (!navigator || !loadingPage ||
                        navigator->getCurrentPage() != loadingPage) {
                        return false;
                    }
                    if (navigator->isTransitioning()) return true;
                    navigator->replace(page);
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
    auto app = agent_client::AgentClientApp::create();
    auto root = app->start();
    auto page = std::dynamic_pointer_cast<LFPage>(root);
    if (!page) page = wrapExampleRoot(root, 0xFFFFFFFF);
    navigator->push(page, true);
#endif
}

void openComponentLab(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    auto app = ComponentLab::create();
    navigator->push(
            wrapExampleRoot(app->start(), 0xFFF5F7FB),
            true);
}

void openReader(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    auto app = ReaderApp::create();
    navigator->push(
            wrapExampleRoot(app->start(), 0xFFF0F0F0),
            true);
}

void openMarkdown(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    auto app = MarkdownApp::create();
    navigator->push(
            wrapExampleRoot(app->start(), 0xFFF8FAFC),
            true);
}

void openDeveloper(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    navigator->push(ProfilePage::create(), true);
}

class ExampleShowcase {
public:
    LFNode::Ptr start() {
        if (!m_navigator) {
            m_navigator = LFNavigator::create();
            auto index = IndexPage::create();
            std::weak_ptr<LFNavigator> weakNavigator = m_navigator;
#if !defined(LEAF_PLATFORM_WEB)
            index->addEntry("examples.entry.koda", [weakNavigator]() {
                openKoda(weakNavigator.lock());
            });
#endif
            index->addEntry("examples.entry.components", [weakNavigator]() {
                openComponentLab(weakNavigator.lock());
            });
            index->addEntry("examples.entry.reader", [weakNavigator]() {
                openReader(weakNavigator.lock());
            });
            index->addEntry("examples.entry.markdown", [weakNavigator]() {
                openMarkdown(weakNavigator.lock());
            });
            index->addEntry("examples.entry.developer", [weakNavigator]() {
                openDeveloper(weakNavigator.lock());
            });
            m_navigator->push(
                    index,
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
