#ifndef AGENT_CLIENT_APP_H
#define AGENT_CLIENT_APP_H

#include "LFEngine.h"

#include <functional>
#include <memory>

namespace agent_client {

using ReadyCallback = std::function<void(LFNode::Ptr)>;

bool isAvailable();
LFNode::Ptr start(ReadyCallback onReady = {});
void initializeFromCommandLine(int argc, char** argv);

class AgentClientApp {
public:
    using Ptr = std::shared_ptr<AgentClientApp>;

    static Ptr create(bool mobile = false);
    LFNode::Ptr start();

private:
    explicit AgentClientApp(bool mobile);

    bool m_mobile = false;
};

} // namespace agent_client

#endif // AGENT_CLIENT_APP_H
