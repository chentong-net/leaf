#import <Foundation/Foundation.h>

#include "HttpClientPlugin.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <utility>

namespace {

struct IOSRequestState {
    explicit IOSRequestState(std::size_t maximum_bytes)
            : maximum_bytes(maximum_bytes) {}

    std::mutex mutex;
    std::condition_variable ready;
    std::deque<std::string> chunks;
    bool response_received = false;
    bool completed = false;
    bool failed = false;
    int status = 0;
    koda::HttpHeaders headers;
    koda::HttpClientErrorKind error_kind = koda::HttpClientErrorKind::other;
    std::string error_message;
    std::size_t received_bytes = 0;
    const std::size_t maximum_bytes;

    void receiveResponse(int response_status, koda::HttpHeaders response_headers) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (completed || failed) return;
            status = response_status;
            headers = std::move(response_headers);
            response_received = true;
        }
        ready.notify_all();
    }

    bool appendData(NSData* data) {
        if (!data || data.length == 0) return true;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (completed || failed) return false;

            const std::size_t size = static_cast<std::size_t>(data.length);
            if (maximum_bytes > 0 &&
                (size > maximum_bytes ||
                 received_bytes > maximum_bytes - size)) {
                failed = true;
                completed = true;
                error_kind = koda::HttpClientErrorKind::response_too_large;
                error_message = "HTTP 响应超过大小上限";
                ready.notify_all();
                return false;
            }

            received_bytes += size;
            chunks.emplace_back(
                    static_cast<const char*>(data.bytes),
                    size);
        }
        ready.notify_all();
        return true;
    }

    void complete() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (completed || failed) return;
            if (!response_received) {
                failed = true;
                error_kind = koda::HttpClientErrorKind::protocol;
                error_message = "HTTP 请求未收到响应";
            }
            completed = true;
        }
        ready.notify_all();
    }

    void fail(koda::HttpClientErrorKind kind, std::string message) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (completed || failed) return;
            failed = true;
            completed = true;
            error_kind = kind;
            error_message = std::move(message);
        }
        ready.notify_all();
    }
};

std::string toStdString(NSString* value) {
    if (!value) return {};
    NSData* data = [value dataUsingEncoding:NSUTF8StringEncoding];
    if (!data) return {};
    return std::string(
            static_cast<const char*>(data.bytes),
            static_cast<std::size_t>(data.length));
}

NSString* toNSString(const std::string& value) {
    return [[NSString alloc] initWithBytes:value.data()
                                    length:value.size()
                                  encoding:NSUTF8StringEncoding];
}

koda::HttpClientErrorKind classifyError(NSError* error) {
    if (error.domain == NSURLErrorDomain) {
        switch (error.code) {
            case NSURLErrorCancelled:
                return koda::HttpClientErrorKind::cancelled;
            case NSURLErrorTimedOut:
                return koda::HttpClientErrorKind::timeout;
            case NSURLErrorSecureConnectionFailed:
            case NSURLErrorServerCertificateHasBadDate:
            case NSURLErrorServerCertificateUntrusted:
            case NSURLErrorServerCertificateHasUnknownRoot:
            case NSURLErrorServerCertificateNotYetValid:
            case NSURLErrorClientCertificateRejected:
            case NSURLErrorClientCertificateRequired:
                return koda::HttpClientErrorKind::tls;
            case NSURLErrorBadURL:
            case NSURLErrorUnsupportedURL:
                return koda::HttpClientErrorKind::protocol;
            case NSURLErrorDataLengthExceedsMaximum:
                return koda::HttpClientErrorKind::response_too_large;
            case NSURLErrorCannotFindHost:
            case NSURLErrorCannotConnectToHost:
            case NSURLErrorDNSLookupFailed:
            case NSURLErrorNetworkConnectionLost:
            case NSURLErrorNotConnectedToInternet:
            case NSURLErrorResourceUnavailable:
                return koda::HttpClientErrorKind::connection;
            default:
                break;
        }
    }
    return koda::HttpClientErrorKind::other;
}

std::string describeError(NSError* error) {
    if (!error) return "IOS HTTP 请求失败";
    return toStdString(error.domain) + " (" +
            std::to_string(error.code) + "): " +
            toStdString(error.localizedDescription);
}

bool readResponseHeaders(
        NSHTTPURLResponse* response,
        koda::HttpHeaders& headers,
        std::string& error) {
    NSDictionary* fields = response.allHeaderFields;
    for (id key in fields) {
        if (![key isKindOfClass:[NSString class]]) {
            error = "HTTP 响应头名称不是字符串";
            return false;
        }
        id value = fields[key];
        if (![value isKindOfClass:[NSString class]]) {
            error = "HTTP 响应头值不是字符串";
            return false;
        }

        const std::string name = toStdString(static_cast<NSString*>(key));
        const std::string header_value =
                toStdString(static_cast<NSString*>(value));
        if (name.empty()) continue;

        const auto existing = headers.find(name);
        if (existing == headers.end()) {
            headers.emplace(name, header_value);
        } else if (!header_value.empty()) {
            if (!existing->second.empty()) existing->second += ", ";
            existing->second += header_value;
        }
    }
    return true;
}

}  // namespace

@interface IOSHttpRequestDelegate : NSObject <NSURLSessionDataDelegate>
- (instancetype)initWithState:(std::shared_ptr<IOSRequestState>)state
              followRedirects:(BOOL)followRedirects
                    verifyTls:(BOOL)verifyTls;
@end

@implementation IOSHttpRequestDelegate {
    std::shared_ptr<IOSRequestState> _state;
    BOOL _followRedirects;
    BOOL _verifyTls;
}

- (instancetype)initWithState:(std::shared_ptr<IOSRequestState>)state
              followRedirects:(BOOL)followRedirects
                    verifyTls:(BOOL)verifyTls {
    self = [super init];
    if (self) {
        _state = std::move(state);
        _followRedirects = followRedirects;
        _verifyTls = verifyTls;
    }
    return self;
}

- (void)URLSession:(NSURLSession*)session
                  dataTask:(NSURLSessionDataTask*)dataTask
        didReceiveResponse:(NSURLResponse*)response
 completionHandler:(void (^)(NSURLSessionResponseDisposition disposition))completionHandler {
    (void)session;
    (void)dataTask;
    if (![response isKindOfClass:[NSHTTPURLResponse class]]) {
        _state->fail(
                koda::HttpClientErrorKind::protocol,
                "HTTP 响应类型无效");
        completionHandler(NSURLSessionResponseCancel);
        return;
    }

    NSHTTPURLResponse* http_response = (NSHTTPURLResponse*)response;
    koda::HttpHeaders headers;
    std::string error;
    if (!readResponseHeaders(http_response, headers, error)) {
        _state->fail(koda::HttpClientErrorKind::protocol, std::move(error));
        completionHandler(NSURLSessionResponseCancel);
        return;
    }

    _state->receiveResponse(
            static_cast<int>(http_response.statusCode),
            std::move(headers));
    completionHandler(NSURLSessionResponseAllow);
}

- (void)URLSession:(NSURLSession*)session
          dataTask:(NSURLSessionDataTask*)dataTask
    didReceiveData:(NSData*)data {
    (void)session;
    if (!_state->appendData(data)) {
        [dataTask cancel];
    }
}

- (void)URLSession:(NSURLSession*)session
                  task:(NSURLSessionTask*)task
        didCompleteWithError:(NSError*)error {
    (void)session;
    (void)task;
    if (!error) {
        _state->complete();
        return;
    }
    _state->fail(classifyError(error), describeError(error));
}

- (void)URLSession:(NSURLSession*)session
                  task:(NSURLSessionTask*)task
 willPerformHTTPRedirection:(NSHTTPURLResponse*)response
        newRequest:(NSURLRequest*)request
 completionHandler:(void (^)(NSURLRequest* _Nullable))completionHandler {
    (void)session;
    (void)task;
    if (_followRedirects) {
        completionHandler(request);
        return;
    }

    koda::HttpHeaders headers;
    std::string error;
    if (!readResponseHeaders(response, headers, error)) {
        _state->fail(koda::HttpClientErrorKind::protocol, std::move(error));
    } else {
        _state->receiveResponse(
                static_cast<int>(response.statusCode),
                std::move(headers));
    }
    completionHandler(nil);
}

- (void)URLSession:(NSURLSession*)session
                  task:(NSURLSessionTask*)task
 didReceiveChallenge:(NSURLAuthenticationChallenge*)challenge
 completionHandler:(void (^)(NSURLSessionAuthChallengeDisposition disposition,
                             NSURLCredential* _Nullable credential))completionHandler {
    (void)session;
    (void)task;
    if (!_verifyTls &&
        [challenge.protectionSpace.authenticationMethod
                isEqualToString:NSURLAuthenticationMethodServerTrust] &&
        challenge.protectionSpace.serverTrust) {
        NSURLCredential* credential =
                [NSURLCredential credentialForTrust:
                        challenge.protectionSpace.serverTrust];
        completionHandler(NSURLSessionAuthChallengeUseCredential, credential);
        return;
    }
    completionHandler(NSURLSessionAuthChallengePerformDefaultHandling, nil);
}

@end

namespace {

class IOSHttpClient final : public koda::HttpClient {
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
        if (request.body.size() >
            static_cast<std::size_t>(std::numeric_limits<NSUInteger>::max())) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::protocol,
                    "HTTP 请求体超过平台内存上限");
        }

        @autoreleasepool {
            NSString* url_text = toNSString(request.url);
            NSString* method = toNSString(request.method);
            NSURL* url = url_text ? [NSURL URLWithString:url_text] : nil;
            if (!url || !method || method.length == 0) {
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::protocol,
                        "HTTP 请求地址或方法无效");
            }

            NSString* scheme = url.scheme.lowercaseString;
            if (![scheme isEqualToString:@"http"] &&
                ![scheme isEqualToString:@"https"]) {
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::protocol,
                        "仅支持 HTTP 和 HTTPS");
            }

            NSMutableURLRequest* native_request =
                    [NSMutableURLRequest requestWithURL:url];
            native_request.HTTPMethod = method;
            native_request.cachePolicy =
                    NSURLRequestReloadIgnoringLocalCacheData;
            for (const auto& [name, value] : request.headers) {
                NSString* header_name = toNSString(name);
                NSString* header_value = toNSString(value);
                if (!header_name || !header_value) {
                    throw koda::HttpClientError(
                            koda::HttpClientErrorKind::protocol,
                            "HTTP 请求头包含无效文本");
                }
                [native_request setValue:header_value
                   forHTTPHeaderField:header_name];
            }

            const bool has_body =
                    !request.body.empty() ||
                    [method caseInsensitiveCompare:@"POST"] == NSOrderedSame;
            if (has_body) {
                native_request.HTTPBody =
                        [NSData dataWithBytes:request.body.data()
                                      length:request.body.size()];
            }

            NSURLSessionConfiguration* configuration =
                    [NSURLSessionConfiguration ephemeralSessionConfiguration];
            const auto timeout =
                    request.read_timeout.count() > 0
                            ? request.read_timeout
                            : request.connection_timeout;
            if (timeout.count() > 0) {
                configuration.timeoutIntervalForRequest =
                        std::chrono::duration<double>(timeout).count();
            }
            configuration.URLCache = nil;
            configuration.requestCachePolicy =
                    NSURLRequestReloadIgnoringLocalCacheData;
            configuration.HTTPCookieStorage = nil;
            configuration.HTTPCookieAcceptPolicy =
                    NSHTTPCookieAcceptPolicyNever;
            configuration.HTTPShouldSetCookies = NO;
            configuration.HTTPShouldUsePipelining = NO;
            configuration.waitsForConnectivity = NO;

            auto state = std::make_shared<IOSRequestState>(
                    request.max_response_bytes);
            IOSHttpRequestDelegate* delegate =
                    [[IOSHttpRequestDelegate alloc]
                            initWithState:state
                          followRedirects:request.follow_redirects
                                verifyTls:request.verify_tls];
            NSOperationQueue* queue = [[NSOperationQueue alloc] init];
            queue.name = @"net.chentong.leaf.koda.http";
            queue.maxConcurrentOperationCount = 1;
            NSURLSession* session =
                    [NSURLSession sessionWithConfiguration:configuration
                                                 delegate:delegate
                                            delegateQueue:queue];
            NSURLSessionDataTask* task =
                    [session dataTaskWithRequest:native_request];
            [task resume];

            bool cancel_requested = false;
            for (;;) {
                std::string chunk;
                bool completed = false;
                {
                    std::unique_lock<std::mutex> lock(state->mutex);
                    state->ready.wait_for(
                            lock,
                            std::chrono::milliseconds(25),
                            [&state] {
                                return !state->chunks.empty() ||
                                        state->completed;
                            });
                    if (!state->chunks.empty()) {
                        chunk = std::move(state->chunks.front());
                        state->chunks.pop_front();
                    } else if (state->completed) {
                        completed = true;
                    }
                }

                if (!cancel_requested &&
                    request.cancellation &&
                    request.cancellation->load(std::memory_order_acquire)) {
                    cancel_requested = true;
                    [task cancel];
                }

                if (!chunk.empty()) {
                    bool keep_reading = true;
                    std::exception_ptr callback_error;
                    try {
                        keep_reading = on_body
                                ? on_body(std::string_view(chunk))
                                : true;
                    } catch (...) {
                        callback_error = std::current_exception();
                    }
                    if (!keep_reading || callback_error) {
                        [task cancel];
                        [session invalidateAndCancel];
                        if (callback_error) {
                            std::rethrow_exception(callback_error);
                        }
                        throw koda::HttpClientError(
                                koda::HttpClientErrorKind::cancelled,
                                "HTTP 请求已取消");
                    }
                }
                if (completed) break;
            }

            koda::HttpResponse response;
            koda::HttpClientErrorKind error_kind =
                    koda::HttpClientErrorKind::other;
            std::string error_message;
            {
                std::lock_guard<std::mutex> lock(state->mutex);
                if (state->failed) {
                    error_kind = state->error_kind;
                    error_message = state->error_message;
                } else if (!state->response_received) {
                    error_kind = koda::HttpClientErrorKind::protocol;
                    error_message = "HTTP 请求未收到响应";
                } else {
                    response.status = state->status;
                    response.headers = state->headers;
                }
            }

            if (!error_message.empty()) {
                [session invalidateAndCancel];
                throw koda::HttpClientError(
                        error_kind,
                        std::move(error_message));
            }

            [session finishTasksAndInvalidate];
            return response;
        }
    }
};

}  // namespace

namespace http_client_plugin {

koda::HttpClientFactory support_http_client() {
    return [] {
        return std::make_unique<IOSHttpClient>();
    };
}

}  // namespace http_client_plugin
