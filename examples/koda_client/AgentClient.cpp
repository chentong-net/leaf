#include "AgentClient.h"

#include "AgentClientPage.h"
#include "AgentClientStore.h"
#include "KodaServerBackground.h"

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
