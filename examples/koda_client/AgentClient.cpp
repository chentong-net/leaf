#include "AgentClient.h"

#include "AgentClientPage.h"
#include "AgentClientStore.h"
#include "KodaServerBackground.h"

#include <string>

namespace agent_client {

AgentClientApp::Ptr AgentClientApp::create(bool mobile) {
    return std::shared_ptr<AgentClientApp>(
            new AgentClientApp(mobile));
}

AgentClientApp::AgentClientApp(bool mobile)
        : m_mobile(mobile) {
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
    m_pageController = AgentClientPage::create(store, m_mobile);

    auto page = LFPage::create();
    page->setBackgroundColor(0xFFFFFFFF);
    m_pageController->mount(page);

    if (!server.requested || server.started) store->connect();
    return page;
}

} // namespace agent_client
