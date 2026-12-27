#ifndef KODA_CLIENT_KODA_SERVER_BACKGROUND_H
#define KODA_CLIENT_KODA_SERVER_BACKGROUND_H

#include <string>

namespace koda_client {

struct KodaServerBackgroundStatus {
    bool requested = false;
    bool started = false;
    std::string baseUrl;
    std::string error;
};

bool startServerInBackground(std::string& error);
KodaServerBackgroundStatus kodaServerBackgroundStatus();

} // namespace koda_client

#endif // KODA_CLIENT_KODA_SERVER_BACKGROUND_H
