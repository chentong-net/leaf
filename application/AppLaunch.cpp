#include "KodaClient.h"
#include "ComponentLab.h"
#include "IndexPage.h"
#include "LFEngine.h"
#include "MarkdownApp.h"
#include "ProfilePage.h"
#include "ReaderApp.h"
#include "view/base/LFPage.h"

#include <memory>

void cmdArgs(int argc, char** argv) {
    koda_client::initializeFromCommandLine(argc, argv);
}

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
    LFNode::Ptr loadingRoot = koda_client::start(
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
        if (koda_client::isAvailable()) {
            index->addEntry(
                    "examples.entry.koda",
                    "examples.description.koda",
                    "icon_smart_toy.png",
                    [weakNavigator]() { openKoda(weakNavigator.lock()); },
                    true);
        }
        index->addEntry(
                "examples.entry.components",
                "examples.description.components",
                "icon_widgets.png",
                [weakNavigator]() {
                    openComponentLab(weakNavigator.lock());
                });
        index->addEntry(
                "examples.entry.reader",
                "examples.description.reader",
                "icon_menu_book.png",
                [weakNavigator]() { openReader(weakNavigator.lock()); });
        index->addEntry(
                "examples.entry.markdown",
                "examples.description.markdown",
                "icon_article.png",
                [weakNavigator]() { openMarkdown(weakNavigator.lock()); });
        index->addEntry(
                "examples.entry.developer",
                "examples.description.developer",
                "icon_developer_mode.png",
                [weakNavigator]() {
                    openDeveloper(weakNavigator.lock());
                });
        navigator->push(index, false);
        return navigator;
    }();
    return root;
}
