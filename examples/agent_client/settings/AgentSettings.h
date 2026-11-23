#ifndef AGENT_CLIENT_SETTINGS_H
#define AGENT_CLIENT_SETTINGS_H

#include <string>

namespace agent_client {

struct AgentEndpointSettings {
    std::string baseUrl = "http://127.0.0.1:58984";
    std::string token;
};

AgentEndpointSettings loadAgentEndpointSettings();
bool saveAgentEndpointSettings(const AgentEndpointSettings& settings);

} // namespace agent_client

#endif // AGENT_CLIENT_SETTINGS_H
