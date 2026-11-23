#include "AgentClient.h"

#include "AgentClientPage.h"
#include "AgentClientStore.h"
#include "AgentSettings.h"

#include <cstdlib>
#include <string>

namespace agent_client {

namespace {

std::string environmentValue(const char* name, const std::string& fallback) {
    const char* value = std::getenv(name);
    return value && *value ? std::string(value) : fallback;
}

} // namespace

AgentClientApp::Ptr AgentClientApp::create() {
    return std::make_shared<AgentClientApp>();
}

LFNode::Ptr AgentClientApp::start() {
    AgentEndpointSettings settings = loadAgentEndpointSettings();
    settings.baseUrl = environmentValue(
            "EASYCODE_BASE_URL",
            settings.baseUrl);
    settings.token = environmentValue(
            "EASYCODE_TOKEN",
            settings.token);

    auto store = AgentClientStore::create(
            settings.baseUrl,
            settings.token);
    m_pageController = AgentClientPage::create(store);

    auto page = LFPage::create();
    page->setBackgroundColor(0xFFFFFFFF);
    m_pageController->mount(page);

    store->connect();
    return page;
}

} // namespace agent_client
