#include "LFAppLaunch.h"

#if defined(LEAF_PLATFORM_ANDROID)
#include "MobileAgentClientApp.h"
#elif defined(LEAF_PLATFORM_MACOS)
#include "MacOSAgentClientApp.h"
#else
#include "AgentClient.h"
#endif

#if defined(LEAF_APP_IMPLEMENTS_CMD_ARGS)
void cmdArgs(int argc, char** argv) {
#if defined(LEAF_PLATFORM_MACOS)
    agent_client::MacOSAgentClientApp::initializeFromCommandLine(argc, argv);
#else
    (void)argc;
    (void)argv;
#endif
}
#endif

LFNode::Ptr createAppRoot() {
#if defined(LEAF_PLATFORM_ANDROID)
    static auto app = agent_client::MobileAgentClientApp::create();
#elif defined(LEAF_PLATFORM_MACOS)
    static auto app = agent_client::MacOSAgentClientApp::create();
#else
    static auto app = agent_client::AgentClientApp::create();
#endif
    return app->start();
}
