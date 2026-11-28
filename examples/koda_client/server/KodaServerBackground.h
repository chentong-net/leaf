#ifndef AGENT_CLIENT_KODA_SERVER_BACKGROUND_H
#define AGENT_CLIENT_KODA_SERVER_BACKGROUND_H

#include <string>

namespace agent_client {

struct KodaServerBackgroundStatus {
    bool requested = false;
    bool started = false;
    std::string baseUrl;
    std::string error;
};

bool startServerInBackground(std::string& error);
KodaServerBackgroundStatus kodaServerBackgroundStatus();

} // namespace agent_client

#endif // AGENT_CLIENT_KODA_SERVER_BACKGROUND_H
