#ifndef AGENT_CLIENT_ANDROID_APP_H
#define AGENT_CLIENT_ANDROID_APP_H

#include "LFEngine.h"

#include <memory>

namespace agent_client {

class AgentClientApp;

class AndroidAgentClientApp {
public:
    using Ptr = std::shared_ptr<AndroidAgentClientApp>;

    static Ptr create();
    LFNode::Ptr start();

private:
    std::shared_ptr<AgentClientApp> m_app;
};

} // namespace agent_client

#endif // AGENT_CLIENT_ANDROID_APP_H
