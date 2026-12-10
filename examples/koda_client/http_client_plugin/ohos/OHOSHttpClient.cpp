#include "HttpClientPlugin.h"

#include "common/util.h"
#include "plugin/LFNativeSender.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace {

constexpr int32_t kOhosErrorTimeout = 2300028;
constexpr int32_t kOhosErrorTooManyRedirects = 2300047;
constexpr int32_t kOhosErrorTlsBase = 2300058;
constexpr int32_t kOhosErrorFileTooLarge = 2300063;

koda::HttpClientErrorKind error_kind(int32_t code) {
    if (code == kOhosErrorTimeout) {
        return koda::HttpClientErrorKind::timeout;
    }
    if (code == kOhosErrorTooManyRedirects) {
        return koda::HttpClientErrorKind::protocol;
    }
    if (code == kOhosErrorFileTooLarge) {
        return koda::HttpClientErrorKind::response_too_large;
    }
    if (code >= kOhosErrorTlsBase && code < kOhosErrorTlsBase + 4) {
        return koda::HttpClientErrorKind::tls;
    }
    if (code >= 2300006 && code <= 2300056) {
        return koda::HttpClientErrorKind::connection;
    }
    return code == 0
            ? koda::HttpClientErrorKind::other
            : koda::HttpClientErrorKind::protocol;
}

uint32_t timeout_milliseconds(std::chrono::milliseconds value) {
    if (value.count() <= 0) return 0;
    return static_cast<uint32_t>(std::min<std::int64_t>(
            value.count(),
            std::numeric_limits<uint32_t>::max()));
}

struct RequestState {
    std::mutex mutex;
    std::condition_variable ready;
    bool completed = false;
    LFMethodResult result;
};

koda::Json encode_request(const koda::HttpRequest& request) {
    koda::Json headers = koda::Json::object();
    for (const auto& [name, value] : request.headers) {
        headers[name] = value;
    }
    return {
        {"method", request.method},
        {"url", request.url},
        {"headers", std::move(headers)},
        {"body", request.body},
        {"connectTimeout", timeout_milliseconds(request.connection_timeout)},
        {"readTimeout", timeout_milliseconds(request.read_timeout)},
        {"followRedirects", request.follow_redirects},
        {"verifyTls", request.verify_tls},
        {"maxResponseBytes", request.max_response_bytes},
    };
}

class OHOSHttpClient final : public koda::HttpClient {
public:
    koda::HttpResponse send(
            const koda::HttpRequest& request,
            const koda::HttpResponseBodyHandler& on_body) override {
        if (request.cancellation &&
            request.cancellation->load(std::memory_order_acquire)) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::cancelled,
                    "HTTP 请求已取消");
        }

        auto state = std::make_shared<RequestState>();
        const int32_t request_id = LFNativeSender::getInstance().send(
                "http_client.request",
                encode_request(request).dump(),
                [state](const LFMethodResult& result) {
                    {
                        std::lock_guard<std::mutex> lock(state->mutex);
                        state->result = result;
                        state->completed = true;
                    }
                    state->ready.notify_all();
                });
        if (request_id <= 0) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::other,
                    "无法创建 OHOS HTTP 请求");
        }

        LFMethodResult result;
        for (;;) {
            std::unique_lock<std::mutex> lock(state->mutex);
            state->ready.wait_for(
                    lock,
                    std::chrono::milliseconds(25),
                    [&state] { return state->completed; });
            if (state->completed) {
                result = state->result;
                break;
            }
            if (request.cancellation &&
                request.cancellation->load(std::memory_order_acquire)) {
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::cancelled,
                        "HTTP 请求已取消");
            }
        }

        if (result.canceled) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::cancelled,
                    result.error.empty()
                            ? "HTTP 请求已取消"
                            : result.error);
        }
        if (!result.ok) {
            throw koda::HttpClientError(
                    error_kind(result.code),
                    result.error.empty()
                            ? "OHOS HTTP 请求失败"
                            : result.error);
        }

        try {
            const koda::Json document = koda::Json::parse(result.data);
            koda::HttpResponse response;
            response.status = document.value("status", 0);
            if (document.contains("headers") &&
                document["headers"].is_object()) {
                for (const auto& [name, value] : document["headers"].items()) {
                    if (value.is_string()) {
                        response.headers[name] = value.get<std::string>();
                    } else {
                        response.headers[name] = value.dump();
                    }
                }
            }
            const std::string body = document.value("body", std::string());
            if (request.max_response_bytes > 0 &&
                body.size() > request.max_response_bytes) {
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::response_too_large,
                        "HTTP 响应超过大小上限");
            }
            if (on_body && !body.empty()) {
                bool keep_reading = true;
                std::exception_ptr callback_error;
                try {
                    keep_reading = on_body(body);
                } catch (...) {
                    callback_error = std::current_exception();
                }
                if (callback_error) {
                    std::rethrow_exception(callback_error);
                }
                if (!keep_reading) {
                    throw koda::HttpClientError(
                            koda::HttpClientErrorKind::cancelled,
                            "HTTP 响应处理已取消");
                }
            }
            return response;
        } catch (const koda::HttpClientError&) {
            throw;
        } catch (const std::exception& exception) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::protocol,
                    std::string("OHOS HTTP 响应解析失败：") + exception.what());
        }
    }
};

} // namespace

namespace http_client_plugin {

koda::HttpClientFactory support_http_client() {
    return [] {
        return std::make_unique<OHOSHttpClient>();
    };
}

} // namespace http_client_plugin
