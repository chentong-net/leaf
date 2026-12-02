#include "HttpClientPlugin.h"
#include "plugin/LFJniLifecycle.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <exception>
#include <limits>
#include <memory>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace {

constexpr jint kJavaErrorConnection = 1;
constexpr jint kJavaErrorTimeout = 2;
constexpr jint kJavaErrorTls = 3;
constexpr jint kJavaErrorCancelled = 4;
constexpr jint kJavaErrorResponseTooLarge = 5;
constexpr jint kJavaErrorProtocol = 6;
constexpr jint kJavaReadError = -2;

struct AndroidHttpBridge {
    JavaVM* vm = nullptr;
    jclass bridge_class = nullptr;
    jmethodID open = nullptr;
    jmethodID status = nullptr;
    jmethodID headers = nullptr;
    jmethodID read = nullptr;
    jmethodID error_kind = nullptr;
    jmethodID error_message = nullptr;
    jmethodID cancel = nullptr;
    jmethodID close = nullptr;
};

AndroidHttpBridge& bridge() {
    static AndroidHttpBridge state;
    return state;
}

std::mutex& bridge_mutex() {
    static std::mutex mutex;
    return mutex;
}

class JniEnvScope {
public:
    JniEnvScope() {
        AndroidHttpBridge& state = bridge();
        if (!state.vm) return;
        jint result = state.vm->GetEnv(
                reinterpret_cast<void**>(&env_),
                JNI_VERSION_1_6);
        if (result == JNI_OK) return;
        if (result != JNI_EDETACHED) return;
        if (state.vm->AttachCurrentThread(&env_, nullptr) == JNI_OK) {
            attached_ = true;
        } else {
            env_ = nullptr;
        }
    }

    ~JniEnvScope() {
        if (!attached_) return;
        AndroidHttpBridge& state = bridge();
        if (state.vm) state.vm->DetachCurrentThread();
    }

    JniEnvScope(const JniEnvScope&) = delete;
    JniEnvScope& operator=(const JniEnvScope&) = delete;

    JNIEnv* get() const {
        return env_;
    }

private:
    JNIEnv* env_ = nullptr;
    bool attached_ = false;
};

void clear_java_exception(JNIEnv* env) {
    if (env && env->ExceptionCheck()) env->ExceptionClear();
}

jstring to_java_string(JNIEnv* env, const std::string& value) {
    return env ? env->NewStringUTF(value.c_str()) : nullptr;
}

std::string from_java_string(JNIEnv* env, jstring value) {
    if (!env || !value) return {};
    const char* characters = env->GetStringUTFChars(value, nullptr);
    if (!characters) {
        clear_java_exception(env);
        return {};
    }
    std::string result(characters);
    env->ReleaseStringUTFChars(value, characters);
    return result;
}

jint timeout_milliseconds(std::chrono::milliseconds timeout) {
    if (timeout.count() <= 0) return 0;
    const auto maximum = std::numeric_limits<jint>::max();
    return static_cast<jint>(
            std::min<std::int64_t>(timeout.count(), maximum));
}

koda::HttpClientErrorKind error_kind(jint value) {
    switch (value) {
        case kJavaErrorConnection:
            return koda::HttpClientErrorKind::connection;
        case kJavaErrorTimeout:
            return koda::HttpClientErrorKind::timeout;
        case kJavaErrorTls:
            return koda::HttpClientErrorKind::tls;
        case kJavaErrorCancelled:
            return koda::HttpClientErrorKind::cancelled;
        case kJavaErrorResponseTooLarge:
            return koda::HttpClientErrorKind::response_too_large;
        case kJavaErrorProtocol:
            return koda::HttpClientErrorKind::protocol;
        default:
            return koda::HttpClientErrorKind::other;
    }
}

void call_java_close(JNIEnv* env, jlong handle) {
    AndroidHttpBridge& state = bridge();
    if (!env || !state.bridge_class || !state.close) return;
    env->CallStaticVoidMethod(state.bridge_class, state.close, handle);
    clear_java_exception(env);
}

void call_java_cancel(jlong handle) {
    JniEnvScope scope;
    JNIEnv* env = scope.get();
    AndroidHttpBridge& state = bridge();
    if (!env || !state.bridge_class || !state.cancel) return;
    env->CallStaticVoidMethod(state.bridge_class, state.cancel, handle);
    clear_java_exception(env);
}

[[noreturn]] void throw_java_error(
        JNIEnv* env,
        jlong handle,
        jint kind) {
    AndroidHttpBridge& state = bridge();
    std::string message;
    if (env && state.bridge_class && state.error_message) {
        auto value = static_cast<jstring>(
                env->CallStaticObjectMethod(
                        state.bridge_class,
                        state.error_message,
                        handle));
        if (env->ExceptionCheck()) {
            clear_java_exception(env);
        } else if (value) {
            message = from_java_string(env, value);
            env->DeleteLocalRef(value);
        }
    }
    if (message.empty()) message = "Android HTTP 请求失败";
    throw koda::HttpClientError(error_kind(kind), std::move(message));
}

class RequestCloseGuard {
public:
    RequestCloseGuard(JNIEnv* env, jlong handle)
        : env_(env), handle_(handle) {}

    ~RequestCloseGuard() {
        close();
    }

    RequestCloseGuard(const RequestCloseGuard&) = delete;
    RequestCloseGuard& operator=(const RequestCloseGuard&) = delete;

    void close() {
        if (closed_) return;
        closed_ = true;
        call_java_close(env_, handle_);
    }

private:
    JNIEnv* env_ = nullptr;
    jlong handle_ = 0;
    bool closed_ = false;
};

class CancellationWatcher {
public:
    CancellationWatcher(
            jlong handle,
            std::shared_ptr<std::atomic<bool>> cancellation)
        : handle_(handle), cancellation_(std::move(cancellation)) {
        if (cancellation_) {
            worker_ = std::thread([this] { watch(); });
        }
    }

    ~CancellationWatcher() {
        stopping_.store(true, std::memory_order_release);
        if (worker_.joinable()) worker_.join();
    }

    CancellationWatcher(const CancellationWatcher&) = delete;
    CancellationWatcher& operator=(const CancellationWatcher&) = delete;

private:
    void watch() {
        while (!stopping_.load(std::memory_order_acquire)) {
            if (cancellation_->load(std::memory_order_acquire)) {
                call_java_cancel(handle_);
                return;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
        }
    }

    jlong handle_ = 0;
    std::shared_ptr<std::atomic<bool>> cancellation_;
    std::atomic<bool> stopping_{false};
    std::thread worker_;
};

koda::HttpHeaders read_headers(JNIEnv* env, jlong handle) {
    AndroidHttpBridge& state = bridge();
    koda::HttpHeaders headers;
    auto values = static_cast<jobjectArray>(
            env->CallStaticObjectMethod(
                    state.bridge_class,
                    state.headers,
                    handle));
    if (env->ExceptionCheck()) {
        clear_java_exception(env);
        throw koda::HttpClientError(
                koda::HttpClientErrorKind::protocol,
                "Android HTTP 响应头读取失败");
    }
    if (!values) return headers;

    const jsize length = env->GetArrayLength(values);
    for (jsize index = 0; index + 1 < length; index += 2) {
        auto name_value = static_cast<jstring>(
                env->GetObjectArrayElement(values, index));
        auto header_value = static_cast<jstring>(
                env->GetObjectArrayElement(values, index + 1));
        const std::string name = from_java_string(env, name_value);
        const std::string value = from_java_string(env, header_value);
        if (name_value) env->DeleteLocalRef(name_value);
        if (header_value) env->DeleteLocalRef(header_value);
        if (name.empty()) continue;
        const auto existing = headers.find(name);
        if (existing == headers.end()) {
            headers.emplace(name, value);
        } else if (!value.empty()) {
            if (!existing->second.empty()) existing->second += ", ";
            existing->second += value;
        }
    }
    env->DeleteLocalRef(values);
    return headers;
}

class AndroidHttpClient final : public koda::HttpClient {
public:
    koda::HttpResponse send(
            const koda::HttpRequest& request,
            const koda::HttpResponseBodyHandler& on_body) override {
        AndroidHttpBridge& state = bridge();
        if (!state.vm || !state.bridge_class) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::other,
                    "Android HTTP module 尚未初始化");
        }
        if (!request.verify_tls) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::tls,
                    "Android HTTP module 不支持关闭 TLS 验证");
        }
        if (request.body.size() >
            static_cast<std::size_t>(std::numeric_limits<jsize>::max())) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::protocol,
                    "Android HTTP 请求体超过 JNI 数组上限");
        }

        JniEnvScope scope;
        JNIEnv* env = scope.get();
        if (!env) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::other,
                    "无法附着 Android HTTP 工作线程");
        }

        const jlong handle = next_handle_.fetch_add(1);
        RequestCloseGuard request_guard(env, handle);
        CancellationWatcher cancellation_watcher(
                handle,
                request.cancellation);

        jstring method = to_java_string(env, request.method);
        jstring url = to_java_string(env, request.url);
        jclass string_class = env->FindClass("java/lang/String");
        if (!string_class) {
            clear_java_exception(env);
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::protocol,
                    "Android HTTP JNI 字符串类型不可用");
        }
        jobjectArray header_names = env->NewObjectArray(
                static_cast<jsize>(request.headers.size()),
                string_class,
                nullptr);
        jobjectArray header_values = env->NewObjectArray(
                static_cast<jsize>(request.headers.size()),
                string_class,
                nullptr);
        env->DeleteLocalRef(string_class);
        jbyteArray body = env->NewByteArray(
                static_cast<jsize>(request.body.size()));

        if (!method || !url || !header_names || !header_values || !body) {
            clear_java_exception(env);
            if (method) env->DeleteLocalRef(method);
            if (url) env->DeleteLocalRef(url);
            if (header_names) env->DeleteLocalRef(header_names);
            if (header_values) env->DeleteLocalRef(header_values);
            if (body) env->DeleteLocalRef(body);
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::protocol,
                    "Android HTTP JNI 参数分配失败");
        }

        if (!request.body.empty()) {
            env->SetByteArrayRegion(
                    body,
                    0,
                    static_cast<jsize>(request.body.size()),
                    reinterpret_cast<const jbyte*>(request.body.data()));
            if (env->ExceptionCheck()) {
                clear_java_exception(env);
                env->DeleteLocalRef(method);
                env->DeleteLocalRef(url);
                env->DeleteLocalRef(header_names);
                env->DeleteLocalRef(header_values);
                env->DeleteLocalRef(body);
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::protocol,
                        "Android HTTP 请求体复制失败");
            }
        }

        jsize header_index = 0;
        for (const auto& [name, value] : request.headers) {
            jstring java_name = to_java_string(env, name);
            jstring java_value = to_java_string(env, value);
            if (!java_name || !java_value) {
                clear_java_exception(env);
                if (java_name) env->DeleteLocalRef(java_name);
                if (java_value) env->DeleteLocalRef(java_value);
                env->DeleteLocalRef(method);
                env->DeleteLocalRef(url);
                env->DeleteLocalRef(header_names);
                env->DeleteLocalRef(header_values);
                env->DeleteLocalRef(body);
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::protocol,
                        "Android HTTP 请求头分配失败");
            }
            env->SetObjectArrayElement(header_names, header_index, java_name);
            env->SetObjectArrayElement(header_values, header_index, java_value);
            env->DeleteLocalRef(java_name);
            env->DeleteLocalRef(java_value);
            ++header_index;
        }

        const jint open_result = env->CallStaticIntMethod(
                state.bridge_class,
                state.open,
                handle,
                method,
                url,
                header_names,
                header_values,
                body,
                timeout_milliseconds(request.connection_timeout),
                timeout_milliseconds(request.read_timeout),
                request.follow_redirects ? JNI_TRUE : JNI_FALSE,
                request.keep_alive ? JNI_TRUE : JNI_FALSE);

        env->DeleteLocalRef(method);
        env->DeleteLocalRef(url);
        env->DeleteLocalRef(header_names);
        env->DeleteLocalRef(header_values);
        env->DeleteLocalRef(body);

        if (env->ExceptionCheck()) {
            clear_java_exception(env);
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::other,
                    "Android HTTP JNI 调用失败");
        }
        if (open_result != 0) {
            throw_java_error(env, handle, open_result);
        }
        if (request.cancellation &&
            request.cancellation->load(std::memory_order_acquire)) {
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::cancelled,
                    "HTTP 请求已取消");
        }

        const jint status = env->CallStaticIntMethod(
                state.bridge_class,
                state.status,
                handle);
        if (env->ExceptionCheck()) {
            clear_java_exception(env);
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::protocol,
                    "Android HTTP 状态码读取失败");
        }

        koda::HttpResponse response;
        response.status = status;
        response.headers = read_headers(env, handle);

        std::vector<jbyte> buffer(32 * 1024);
        jbyteArray java_buffer = env->NewByteArray(
                static_cast<jsize>(buffer.size()));
        if (!java_buffer) {
            clear_java_exception(env);
            throw koda::HttpClientError(
                    koda::HttpClientErrorKind::protocol,
                    "Android HTTP 响应缓冲区分配失败");
        }

        std::size_t received = 0;
        std::exception_ptr callback_error;
        while (true) {
            const jint count = env->CallStaticIntMethod(
                    state.bridge_class,
                    state.read,
                    handle,
                    java_buffer);
            if (env->ExceptionCheck()) {
                clear_java_exception(env);
                env->DeleteLocalRef(java_buffer);
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::other,
                        "Android HTTP 读取调用失败");
            }
            if (count == -1) break;
            if (count == kJavaReadError) {
                const jint kind = env->CallStaticIntMethod(
                        state.bridge_class,
                        state.error_kind,
                        handle);
                env->DeleteLocalRef(java_buffer);
                throw_java_error(env, handle, kind);
            }
            if (count < 0 ||
                count > static_cast<jint>(buffer.size())) {
                env->DeleteLocalRef(java_buffer);
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::protocol,
                        "Android HTTP 返回了非法读取长度");
            }
            if (count == 0) continue;

            const std::size_t chunk_size = static_cast<std::size_t>(count);
            if (request.max_response_bytes > 0 &&
                (chunk_size > request.max_response_bytes ||
                 received > request.max_response_bytes - chunk_size)) {
                call_java_cancel(handle);
                env->DeleteLocalRef(java_buffer);
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::response_too_large,
                        "HTTP 响应超过大小上限");
            }

            env->GetByteArrayRegion(
                    java_buffer,
                    0,
                    count,
                    buffer.data());
            if (env->ExceptionCheck()) {
                clear_java_exception(env);
                env->DeleteLocalRef(java_buffer);
                throw koda::HttpClientError(
                        koda::HttpClientErrorKind::protocol,
                        "Android HTTP 响应数据复制失败");
            }
            received += chunk_size;
            if (!on_body) continue;
            bool keep_reading = true;
            try {
                keep_reading = on_body(std::string_view(
                        reinterpret_cast<const char*>(buffer.data()),
                        chunk_size));
            } catch (...) {
                callback_error = std::current_exception();
                call_java_cancel(handle);
                break;
            }
            if (!keep_reading) {
                callback_error = std::make_exception_ptr(
                        koda::HttpClientError(
                                koda::HttpClientErrorKind::cancelled,
                                "HTTP 请求已取消"));
                call_java_cancel(handle);
                break;
            }
        }

        env->DeleteLocalRef(java_buffer);
        if (callback_error) std::rethrow_exception(callback_error);
        return response;
    }

private:
    std::atomic<jlong> next_handle_{1};
};

}  // namespace

namespace http_client_plugin {

void initializeAndroidHttpClient(JNIEnv* env) {
    if (!env) return;
    std::lock_guard<std::mutex> lock(bridge_mutex());
    AndroidHttpBridge& state = bridge();
    if (state.bridge_class) return;

    JavaVM* vm = nullptr;
    if (env->GetJavaVM(&vm) != JNI_OK || !vm) return;

    jclass local_class = env->FindClass(
            "net/chentong/leaf/android/plugin/httpclient/"
            "AndroidHttpClientBridge");
    if (!local_class) {
        clear_java_exception(env);
        return;
    }

    jmethodID open = env->GetStaticMethodID(
            local_class,
            "open",
            "(JLjava/lang/String;Ljava/lang/String;"
            "[Ljava/lang/String;[Ljava/lang/String;[BIIZZ)I");
    jmethodID status = env->GetStaticMethodID(
            local_class, "status", "(J)I");
    jmethodID headers = env->GetStaticMethodID(
            local_class, "headers", "(J)[Ljava/lang/String;");
    jmethodID read = env->GetStaticMethodID(
            local_class, "read", "(J[B)I");
    jmethodID error_kind = env->GetStaticMethodID(
            local_class, "errorKind", "(J)I");
    jmethodID error_message = env->GetStaticMethodID(
            local_class, "errorMessage", "(J)Ljava/lang/String;");
    jmethodID cancel = env->GetStaticMethodID(
            local_class, "cancel", "(J)V");
    jmethodID close = env->GetStaticMethodID(
            local_class, "close", "(J)V");
    if (env->ExceptionCheck() ||
        !open || !status || !headers || !read ||
        !error_kind || !error_message || !cancel || !close) {
        clear_java_exception(env);
        env->DeleteLocalRef(local_class);
        return;
    }

    state.vm = vm;
    state.bridge_class = static_cast<jclass>(
            env->NewGlobalRef(local_class));
    state.open = open;
    state.status = status;
    state.headers = headers;
    state.read = read;
    state.error_kind = error_kind;
    state.error_message = error_message;
    state.cancel = cancel;
    state.close = close;
    env->DeleteLocalRef(local_class);
}

void shutdownAndroidHttpClient(JNIEnv* env) {
    std::lock_guard<std::mutex> lock(bridge_mutex());
    AndroidHttpBridge& state = bridge();
    if (env && state.bridge_class) {
        env->DeleteGlobalRef(state.bridge_class);
    }
    state = {};
}

koda::HttpClientFactory support_http_client() {
    return [] {
        return std::make_unique<AndroidHttpClient>();
    };
}

}  // namespace http_client_plugin

namespace {

struct AndroidHttpClientLifecycleRegistration {
    AndroidHttpClientLifecycleRegistration() {
        LFJniLifecycle::registerHandlers(
                http_client_plugin::initializeAndroidHttpClient,
                http_client_plugin::shutdownAndroidHttpClient);
    }
};

AndroidHttpClientLifecycleRegistration androidHttpClientLifecycleRegistration;

} // namespace
