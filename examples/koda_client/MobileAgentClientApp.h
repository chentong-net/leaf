#ifndef AGENT_CLIENT_MOBILE_APP_H
#define AGENT_CLIENT_MOBILE_APP_H

#include "LFEngine.h"

#include <functional>
#include <memory>

namespace agent_client {

class AgentClientApp;

class MobileAgentClientApp
        : public std::enable_shared_from_this<MobileAgentClientApp> {
public:
    using Ptr = std::shared_ptr<MobileAgentClientApp>;

    static Ptr create();
    LFNode::Ptr start();
    LFNode::Ptr start(std::function<void(LFNode::Ptr)> onReady);

private:
    static LFNode::Ptr createStatusPage(
            const std::string& title,
            const std::string& detail,
            uint32_t detailColor);
    void showFailure(
            const std::string& title,
            const std::string& detail);
    bool notifyReady(LFNode::Ptr root);

    std::shared_ptr<AgentClientApp> m_app;
    LFNode::Ptr m_root;
    std::function<void(LFNode::Ptr)> m_onReady;
};

} // namespace agent_client

#endif // AGENT_CLIENT_MOBILE_APP_H
