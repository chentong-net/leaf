#include "HttplibNetworkClient.h"

#include "httplib.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>

namespace agent_client {

namespace {

class HttplibTask final : public NetworkTask {
public:
    void cancel() override { m_cancelled.store(true); }
    bool isCancelled() const override { return m_cancelled.load(); }

private:
    std::atomic<bool> m_cancelled{false};
};

std::string trimTrailingSlash(std::string value) {
    while (!value.empty() && value.back() == '/') {
        value.pop_back();
    }
    return value;
}

httplib::Headers toHttplibHeaders(
        const std::vector<std::pair<std::string, std::string>>& headers) {
    httplib::Headers result;
    for (const auto& [name, value] : headers) {
        result.emplace(name, value);
    }
    return result;
}

std::vector<std::pair<std::string, std::string>> fromHttplibHeaders(
        const httplib::Headers& headers) {
    std::vector<std::pair<std::string, std::string>> result;
    result.reserve(headers.size());
    for (const auto& [name, value] : headers) {
        result.emplace_back(name, value);
    }
    return result;
}

void configureClient(httplib::Client& client, int timeoutMs) {
    const int safeTimeout = std::max(1, timeoutMs);
    const auto timeout = std::chrono::milliseconds(safeTimeout);
    client.set_connection_timeout(timeout);
    client.set_read_timeout(timeout);
    client.set_write_timeout(timeout);
    client.set_follow_location(true);
    client.set_keep_alive(false);
}

std::string describeError(httplib::Error error) {
    switch (error) {
        case httplib::Error::Connection:
            return "无法连接 EasyCode Server，请检查服务地址和进程状态";
        case httplib::Error::BindIPAddress:
            return "网络客户端绑定地址失败";
        case httplib::Error::Read:
            return "读取 EasyCode Server 响应超时或失败";
        case httplib::Error::Write:
            return "向 EasyCode Server 发送请求失败";
        case httplib::Error::ExceedRedirectCount:
            return "EasyCode Server 重定向次数过多";
        case httplib::Error::Canceled:
            return "请求已取消";
        default:
            return httplib::to_string(error);
    }
}

std::string requestPath(const std::string& prefix, const std::string& path) {
    if (prefix.empty()) {
        return path.empty() ? "/" : path;
    }
    if (path.empty()) return prefix;
    if (path.front() == '/') return prefix + path;
    return prefix + "/" + path;
}

void deliverResponse(
        httplib::Client& client,
        const std::string& path,
        const httplib::Headers& headers,
        const NetworkRequest& request,
        const NetworkResponseHandler& handler,
        const std::shared_ptr<HttplibTask>& task) {
    if (task->isCancelled()) {
        NetworkResponse cancelled;
        cancelled.error = "请求已取消";
        if (handler) handler(std::move(cancelled));
        return;
    }

    httplib::Result result;
    switch (request.method) {
        case HttpMethod::Post:
            result = request.body.empty()
                    ? client.Post(path, headers)
                    : client.Post(
                              path,
                              headers,
                              request.body,
                              "application/json");
            break;
        case HttpMethod::Put:
            result = client.Put(path, headers, request.body, "application/json");
            break;
        case HttpMethod::Patch:
            result = client.Patch(path, headers, request.body, "application/json");
            break;
        case HttpMethod::Delete:
            result = request.body.empty()
                    ? client.Delete(path, headers)
                    : client.Delete(path, headers, request.body, "application/json");
            break;
        case HttpMethod::Get:
        default:
            result = client.Get(path, headers);
            break;
    }

    NetworkResponse response;
    if (!result) {
        response.error = task->isCancelled()
                ? "请求已取消"
                : describeError(result.error());
    } else {
        response.status = result->status;
        response.headers = fromHttplibHeaders(result->headers);
        response.body = result->body;
    }
    if (handler) handler(std::move(response));
}

} // namespace

HttplibNetworkClient::HttplibNetworkClient(std::string baseUrl)
    : m_baseUrl(std::move(baseUrl)) {
}

void HttplibNetworkClient::setBaseUrl(const std::string& baseUrl) {
    std::lock_guard<std::mutex> lock(m_mutex);
    m_baseUrl = baseUrl;
}

std::string HttplibNetworkClient::getBaseUrl() const {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_baseUrl;
}

HttplibNetworkClient::Endpoint HttplibNetworkClient::endpointSnapshot() const {
    const std::string baseUrl = getBaseUrl();
    Endpoint endpoint;
    if (baseUrl.rfind("http://", 0) != 0) {
        endpoint.error = "当前仅支持 http:// 类型的 EasyCode 服务地址";
        return endpoint;
    }

    const size_t pathStart = baseUrl.find('/', 7);
    endpoint.origin = pathStart == std::string::npos
            ? baseUrl
            : baseUrl.substr(0, pathStart);
    endpoint.origin = trimTrailingSlash(endpoint.origin);
    endpoint.pathPrefix = pathStart == std::string::npos
            ? std::string()
            : trimTrailingSlash(baseUrl.substr(pathStart));
    if (endpoint.origin.size() <= 7) {
        endpoint.error = "服务地址格式无效";
    }
    return endpoint;
}

std::shared_ptr<NetworkTask> HttplibNetworkClient::send(
        NetworkRequest request,
        NetworkResponseHandler handler) {
    auto task = std::make_shared<HttplibTask>();
    const Endpoint endpoint = endpointSnapshot();
    std::thread([endpoint,
                 request = std::move(request),
                 handler = std::move(handler),
                 task]() mutable {
        if (!endpoint.error.empty()) {
            NetworkResponse response;
            response.error = endpoint.error;
            if (handler) handler(std::move(response));
            return;
        }

        httplib::Client client(endpoint.origin);
        configureClient(client, request.timeoutMs);
        deliverResponse(
                client,
                requestPath(endpoint.pathPrefix, request.path),
                toHttplibHeaders(request.headers),
                request,
                handler,
                task);
    }).detach();
    return task;
}

std::shared_ptr<NetworkTask> HttplibNetworkClient::openStream(
        NetworkRequest request,
        NetworkStreamStartHandler onStart,
        NetworkStreamChunkHandler onChunk,
        NetworkStreamCompleteHandler onComplete) {
    auto task = std::make_shared<HttplibTask>();
    const Endpoint endpoint = endpointSnapshot();
    std::thread([endpoint,
                 request = std::move(request),
                 onStart = std::move(onStart),
                 onChunk = std::move(onChunk),
                 onComplete = std::move(onComplete),
                 task]() mutable {
        NetworkStreamComplete completion;
        if (!endpoint.error.empty()) {
            completion.error = endpoint.error;
            if (onComplete) onComplete(completion);
            return;
        }

        httplib::Client client(endpoint.origin);
        configureClient(client, request.timeoutMs);
        auto headers = toHttplibHeaders(request.headers);
        bool started = false;
        bool startAccepted = false;
        std::string startError;

        const std::string path = requestPath(endpoint.pathPrefix, request.path);
        auto result = client.Get(
                path,
                headers,
                [&](const httplib::Response& response) {
                    if (task->isCancelled()) return false;
                    NetworkStreamStart start;
                    start.status = response.status;
                    start.headers = fromHttplibHeaders(response.headers);
                    started = true;
                    startAccepted = !onStart || onStart(start);
                    if (!startAccepted) {
                        startError = "数据流被调用方终止";
                    }
                    return startAccepted;
                },
                [&](const char* data, size_t length) {
                    if (task->isCancelled() || !startAccepted || length == 0) {
                        return !task->isCancelled() && startAccepted;
                    }
                    return !onChunk ||
                            onChunk(std::string_view(data, length));
                });

        if (task->isCancelled()) {
            completion.cancelled = true;
            completion.error = "数据流已取消";
        } else if (!result) {
            completion.error = describeError(result.error());
            if (!startError.empty()) completion.error = startError;
        } else {
            completion.ok = result->status >= 200 && result->status < 300;
            if (!completion.ok) {
                completion.error = "HTTP " + std::to_string(result->status);
            }
        }
        if (!started && completion.error.empty()) {
            completion.error = "服务端未建立事件流";
        }
        if (onComplete) onComplete(completion);
    }).detach();
    return task;
}

} // namespace agent_client
