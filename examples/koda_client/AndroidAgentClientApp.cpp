#include "AndroidAgentClientApp.h"

#include "AgentClient.h"
#include "KodaServerBackground.h"

#include <string>

namespace agent_client {

AndroidAgentClientApp::Ptr AndroidAgentClientApp::create() {
    auto app = std::make_shared<AndroidAgentClientApp>();
    app->m_app = AgentClientApp::create(true);
    return app;
}

LFNode::Ptr AndroidAgentClientApp::start() {
    std::string error;
    if (!startServerInBackground(error)) {
        // The page reports the startup error through AgentClientStore.
    }
    return m_app->start();
}

} // namespace agent_client
