#ifndef AGENT_CLIENT_ANDROID_APP_H
#define AGENT_CLIENT_ANDROID_APP_H

#include "LFEngine.h"

#include <functional>
#include <memory>

namespace agent_client {

class AgentClientApp;

class AndroidAgentClientApp
        : public std::enable_shared_from_this<AndroidAgentClientApp> {
public:
    using Ptr = std::shared_ptr<AndroidAgentClientApp>;

    static Ptr create();
    LFNode::Ptr start();

private:
    static LFNode::Ptr createStatusPage(
            const std::string& title,
            const std::string& detail,
            uint32_t detailColor);
    void showFailure(
            const std::string& title,
            const std::string& detail);

    std::shared_ptr<AgentClientApp> m_app;
    LFNode::Ptr m_loadingPage;
    bool m_started = false;
};

} // namespace agent_client

#endif // AGENT_CLIENT_ANDROID_APP_H
