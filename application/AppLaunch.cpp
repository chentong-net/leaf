#include "LFAppLaunch.h"
#include "AgentClient.h"

LFNode::Ptr createAppRoot() {
    static auto app = agent_client::AgentClientApp::create();
    return app->start();
}
