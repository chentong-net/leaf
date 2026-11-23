#include "AgentClient.h"

#include "AgentClientPage.h"
#include "AgentClientStore.h"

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
    const std::string baseUrl = environmentValue(
            "EASYCODE_BASE_URL",
            "http://127.0.0.1:58984");
    const std::string token = environmentValue("EASYCODE_TOKEN", "");

    auto store = AgentClientStore::create(baseUrl, token);
    m_pageController = AgentClientPage::create(store);

    auto page = LFPage::create();
    page->setBackgroundColor(0xFFFFFFFF);
    m_pageController->mount(page);

    store->connect();
    return page;
}

} // namespace agent_client
