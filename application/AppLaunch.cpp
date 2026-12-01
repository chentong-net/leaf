#include "LFAppLaunch.h"

#if defined(LEAF_PLATFORM_ANDROID)
#include "AndroidAgentClientApp.h"
#elif defined(LEAF_PLATFORM_MACOS)
#include "MacOSAgentClientApp.h"
#else
#include "AgentClient.h"
#endif

LFNode::Ptr createAppRoot() {
#if defined(LEAF_PLATFORM_ANDROID)
    static auto app = agent_client::AndroidAgentClientApp::create();
#elif defined(LEAF_PLATFORM_MACOS)
    static auto app = agent_client::MacOSAgentClientApp::create();
#else
    static auto app = agent_client::AgentClientApp::create();
#endif
    return app->start();
}
