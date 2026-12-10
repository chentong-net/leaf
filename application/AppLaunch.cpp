#include "view/base/LFNode.h"

#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
#include "MobileAgentClientApp.h"
#elif defined(LEAF_PLATFORM_MACOS)
#include "MacOSAgentClientApp.h"
#else
#include "AgentClient.h"
#endif

#if defined(LEAF_PLATFORM_MACOS)
void cmdArgs(int argc, char** argv) {
    agent_client::MacOSAgentClientApp::initializeFromCommandLine(argc, argv);
}
#endif

LFNode::Ptr createAppRoot() {
#if defined(LEAF_PLATFORM_ANDROID) || \
        defined(LEAF_PLATFORM_IOS) || \
        defined(LEAF_PLATFORM_OHOS)
    static auto app = agent_client::MobileAgentClientApp::create();
#elif defined(LEAF_PLATFORM_MACOS)
    static auto app = agent_client::MacOSAgentClientApp::create();
#else
    static auto app = agent_client::AgentClientApp::create();
#endif
    return app->start();
}
