#include "AgentClient.h"
#include "ComponentLab.h"
#include "IndexPage.h"
#include "LFEngine.h"
#include "MarkdownApp.h"
#include "ProfilePage.h"
#include "ReaderApp.h"
#include "view/base/LFPage.h"

#include <memory>

#if defined(LEAF_PLATFORM_MACOS)
#include "MacOSAgentClientApp.h"
#endif

#if defined(LEAF_PLATFORM_MACOS)
void cmdArgs(int argc, char** argv) {
    agent_client::MacOSAgentClientApp::initializeFromCommandLine(argc, argv);
}
#endif

namespace {

LFPage::Ptr asPage(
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

    struct PendingPage {
        std::weak_ptr<LFNavigator> navigator;
        std::weak_ptr<LFPage> loadingPage;
    };

    auto pending = std::make_shared<PendingPage>();
    pending->navigator = navigator;
    LFNode::Ptr loadingRoot = agent_client::start(
            [pending](LFNode::Ptr root) {
                auto page = asPage(root, 0xFFFFFFFF);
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
    auto loadingPage = asPage(loadingRoot, 0xFFFFFFFF);
    pending->loadingPage = loadingPage;
    navigator->push(loadingPage, true);
}

void openComponentLab(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    auto app = ComponentLab::create();
    navigator->push(
            asPage(app->start(), 0xFFF5F7FB),
            true);
}

void openReader(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    auto app = ReaderApp::create();
    navigator->push(
            asPage(app->start(), 0xFFF0F0F0),
            true);
}

void openMarkdown(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    auto app = MarkdownApp::create();
    navigator->push(
            asPage(app->start(), 0xFFF8FAFC),
            true);
}

void openDeveloper(const std::shared_ptr<LFNavigator>& navigator) {
    if (!navigator) return;
    navigator->push(ProfilePage::create(), true);
}

} // namespace

LFNode::Ptr createAppRoot() {
    static const LFNode::Ptr root = []() -> LFNode::Ptr {
        auto navigator = LFNavigator::create();
        auto index = IndexPage::create();
        std::weak_ptr<LFNavigator> weakNavigator = navigator;
        if (agent_client::isAvailable()) {
            index->addEntry("examples.entry.koda", [weakNavigator]() {
                openKoda(weakNavigator.lock());
            });
        }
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
        navigator->push(index, false);
        return navigator;
    }();
    return root;
}
