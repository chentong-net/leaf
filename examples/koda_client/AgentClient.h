#ifndef AGENT_CLIENT_APP_H
#define AGENT_CLIENT_APP_H

#include "LFEngine.h"

#include <memory>

namespace agent_client {

class AgentClientApp {
public:
    using Ptr = std::shared_ptr<AgentClientApp>;

    static Ptr create();
    LFNode::Ptr start();

private:
    std::shared_ptr<class KodaServerProcess> m_serverProcess;
    std::shared_ptr<class AgentClientPage> m_pageController;
};

} // namespace agent_client

#endif // AGENT_CLIENT_APP_H
