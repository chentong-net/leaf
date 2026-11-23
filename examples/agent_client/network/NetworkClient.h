#ifndef AGENT_CLIENT_NETWORK_CLIENT_H
#define AGENT_CLIENT_NETWORK_CLIENT_H

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace agent_client {

enum class HttpMethod {
    Get,
    Post,
    Put,
    Patch,
    Delete
};

struct NetworkRequest {
    HttpMethod method = HttpMethod::Get;
    std::string path;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    int timeoutMs = 20000;
};

struct NetworkResponse {
    int status = 0;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string body;
    std::string error;
};

struct NetworkStreamStart {
    int status = 0;
    std::vector<std::pair<std::string, std::string>> headers;
    std::string error;
};

struct NetworkStreamComplete {
    bool ok = false;
    bool cancelled = false;
    std::string error;
};

class NetworkTask {
public:
    virtual ~NetworkTask() = default;
    virtual void cancel() = 0;
    virtual bool isCancelled() const = 0;
};

using NetworkResponseHandler = std::function<void(NetworkResponse)>;
using NetworkStreamStartHandler = std::function<bool(const NetworkStreamStart&)>;
using NetworkStreamChunkHandler = std::function<bool(std::string_view)>;
using NetworkStreamCompleteHandler = std::function<void(const NetworkStreamComplete&)>;

/**
 * Project-owned transport boundary. Implementations may use a different HTTP
 * library without exposing implementation types to API or UI layers.
 */
class NetworkClient {
public:
    virtual ~NetworkClient() = default;

    virtual void setBaseUrl(const std::string& baseUrl) = 0;
    virtual std::string getBaseUrl() const = 0;

    virtual std::shared_ptr<NetworkTask> send(
            NetworkRequest request,
            NetworkResponseHandler handler) = 0;

    virtual std::shared_ptr<NetworkTask> openStream(
            NetworkRequest request,
            NetworkStreamStartHandler onStart,
            NetworkStreamChunkHandler onChunk,
            NetworkStreamCompleteHandler onComplete) = 0;
};

} // namespace agent_client

#endif // AGENT_CLIENT_NETWORK_CLIENT_H
