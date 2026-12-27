#include "AgentClient.h"

#include "AgentClientPage.h"
#include "AgentClientStore.h"
#include "KodaServerBackground.h"

#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
#include "MobileAgentClientApp.h"
#endif

#include <string>
#include <string_view>
#include <utility>

namespace {

bool hasArgument(int argc, char** argv, const char* expected) {
    for (int index = 1; index < argc; ++index) {
        if (argv[index] && std::string_view(argv[index]) == expected) {
            return true;
        }
    }
    return false;
}

} // namespace

namespace agent_client {

namespace {

class AgentClientRootPage final : public LFPage {
public:
    explicit AgentClientRootPage(std::shared_ptr<AgentClientPage> controller)
            : m_controller(std::move(controller)) {
    }

private:
    std::shared_ptr<AgentClientPage> m_controller;
};

} // namespace

bool isAvailable() {
#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS) || \
        defined(LEAF_PLATFORM_MACOS) || \
        defined(LEAF_PLATFORM_WINDOWS)
    return true;
#else
    return false;
#endif
}

LFNode::Ptr start(ReadyCallback onReady) {
#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
    auto app = MobileAgentClientApp::create();
    return app->start(
            [app, onReady = std::move(onReady)](LFNode::Ptr root) {
                (void)app;
                if (onReady) onReady(std::move(root));
            });
#elif defined(LEAF_PLATFORM_MACOS) || defined(LEAF_PLATFORM_WINDOWS)
    (void)onReady;
    auto app = AgentClientApp::create();
    return app->start();
#else
    (void)onReady;
    return std::make_shared<LFNode>();
#endif
}

AgentClientApp::Ptr AgentClientApp::create(bool mobile) {
    return std::shared_ptr<AgentClientApp>(
            new AgentClientApp(mobile));
}

AgentClientApp::AgentClientApp(bool mobile)
        : m_mobile(mobile) {
}

void AgentClientApp::initializeFromCommandLine(int argc, char** argv) {
    if (!hasArgument(argc, argv, "--server")) return;
    std::string error;
    (void)startServerInBackground(error);
}

LFNode::Ptr AgentClientApp::start() {
    const KodaServerBackgroundStatus server =
            kodaServerBackgroundStatus();
    const std::string baseUrl = server.baseUrl.empty()
            ? std::string("http://127.0.0.1:8080")
            : server.baseUrl;
    auto store = AgentClientStore::create(
            baseUrl);
    if (server.requested && !server.started) {
        store->reportStartupError(server.error);
    }
    auto controller = AgentClientPage::create(store, m_mobile);
    auto page = std::make_shared<AgentClientRootPage>(controller);
    page->setBackgroundColor(0xFFFFFFFF);
    controller->mount(page);

    if (!server.requested || server.started) store->connect();
    return page;
}

} // namespace agent_client
