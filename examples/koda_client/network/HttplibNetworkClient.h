#ifndef AGENT_CLIENT_HTTPLIB_NETWORK_CLIENT_H
#define AGENT_CLIENT_HTTPLIB_NETWORK_CLIENT_H

#include "NetworkClient.h"

#include <mutex>
#include <string>

namespace agent_client {

class HttplibNetworkClient final : public NetworkClient {
public:
    explicit HttplibNetworkClient(std::string baseUrl = "http://127.0.0.1:58984");

    void setBaseUrl(const std::string& baseUrl) override;
    std::string getBaseUrl() const override;

    std::shared_ptr<NetworkTask> send(
            NetworkRequest request,
            NetworkResponseHandler handler) override;

    std::shared_ptr<NetworkTask> openStream(
            NetworkRequest request,
            NetworkStreamStartHandler onStart,
            NetworkStreamChunkHandler onChunk,
            NetworkStreamCompleteHandler onComplete) override;

private:
    struct Endpoint {
        std::string origin;
        std::string pathPrefix;
        std::string error;
    };

    Endpoint endpointSnapshot() const;

    mutable std::mutex m_mutex;
    std::string m_baseUrl;
};

} // namespace agent_client

#endif // AGENT_CLIENT_HTTPLIB_NETWORK_CLIENT_H
