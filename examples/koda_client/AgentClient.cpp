#include "AgentClient.h"

#include "AgentClientPage.h"
#include "AgentClientStore.h"
#include "KodaServerProcess.h"

#include <string>
#include <utility>

namespace agent_client {

AgentClientApp::Ptr AgentClientApp::create() {
    return std::make_shared<AgentClientApp>();
}

LFNode::Ptr AgentClientApp::start() {
    m_serverProcess = KodaServerProcess::create();
    std::string serverError;
    const bool serverStarted = m_serverProcess->start(serverError);
    auto store = AgentClientStore::create(
            serverStarted
                    ? m_serverProcess->baseUrl()
                    : std::string("http://127.0.0.1:8080"));
    if (!serverStarted) store->reportStartupError(std::move(serverError));
    m_pageController = AgentClientPage::create(store);

    auto page = LFPage::create();
    page->setBackgroundColor(0xFFFFFFFF);
    m_pageController->mount(page);

    if (serverStarted) store->connect();
    return page;
}

} // namespace agent_client
