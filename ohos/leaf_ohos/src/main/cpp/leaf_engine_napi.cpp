#include "napi/native_api.h"
#include <rawfile/raw_file_manager.h>
#include "LFEngine.h"
#include "event/LFEventDispatcher.h"
#include "plugin/LFNativeSender.h"
#include "text/LFTextLayout.h"
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <thread>
#include <atomic>
#include <deque>
#include <future>
#include <mutex>
#include <memory>
#include <string_view>

extern "C" {
void leaf_init(std::function<std::vector<unsigned char>(const char *path)> loader);
void leaf_update_size(float w, float h, float d);
void leaf_render();
void leaf_eval_js(const char* code);
void leaf_shutdown();
}

NativeResourceManager* g_resMgr = nullptr;
OHNativeWindow* g_window = nullptr;

// 线程控制
std::thread* g_renderThread = nullptr;
std::atomic<bool> g_isRunning = false;
std::atomic<bool> g_isWindowChanged = true;

// 屏幕信息
std::atomic<int> g_width = 0; // dp
std::atomic<int> g_height = 0; // dp
std::atomic<float> g_density = 1.0f;

std::mutex g_pluginBridgeMutex;
napi_threadsafe_function g_pluginDispatchTsfn = nullptr;
std::atomic<uint64_t> g_pluginDispatchGeneration{0};
std::mutex g_inputQueueMutex;
std::atomic<bool> g_clearTextInputFocusRequested{false};

namespace {

struct PendingMethodCall {
    int32_t requestId = 0;
    std::string method;
    std::string args;
};

enum class PendingInputType {
    Touch,
    TextDelta,
    Key
};

struct PendingInputEvent {
    PendingInputType inputType = PendingInputType::Touch;

    LFTouchEventType touchType = LFTouchEventType::Down;
    std::vector<LFTouchPoint> touches;
    std::vector<LFTouchID> changedIds;

    std::string previousText;
    std::string nextText;

    LFKeyEventType keyType = LFKeyEventType::Down;
    LFKeyCode keyCode = LFKeyCode::Unknown;
    uint32_t modifiers = LFKeyModNone;
    bool repeat = false;
};

std::deque<PendingInputEvent> g_pendingInputEvents;

std::string ToStdString(napi_env env, napi_value value) {
    if (!env || !value) {
        return "";
    }
    size_t length = 0;
    if (napi_get_value_string_utf8(env, value, nullptr, 0, &length) != napi_ok) {
        return "";
    }
    std::string out(length + 1, '\0');
    if (length == 0) {
        return "";
    }
    size_t copied = 0;
    if (napi_get_value_string_utf8(env, value, out.data(), out.size(), &copied) != napi_ok) {
        return "";
    }
    out.resize(copied);
    return out;
}

void ResolveBridgeError(int32_t requestId, int32_t code, const char* error) {
    LFMethodResult result;
    result.requestId = requestId;
    result.ok = false;
    result.code = code;
    result.error = error ? error : "bridge_error";
    LFNativeSender::getInstance().resolve(result);
}

void CallPluginDispatcher(napi_env env, napi_value jsCallback, void* context, void* data) {
    std::unique_ptr<PendingMethodCall> call(static_cast<PendingMethodCall*>(data));
    if (!call) {
        return;
    }
    if (!env || !jsCallback) {
        return;
    }

    napi_value global = nullptr;
    napi_get_global(env, &global);

    napi_value argv[3] = {nullptr, nullptr, nullptr};
    napi_create_string_utf8(env, call->method.c_str(), NAPI_AUTO_LENGTH, &argv[0]);
    napi_create_int32(env, call->requestId, &argv[1]);
    napi_create_string_utf8(env, call->args.c_str(), NAPI_AUTO_LENGTH, &argv[2]);

    napi_value ignored = nullptr;
    napi_status status = napi_call_function(env, global, jsCallback, 3, argv, &ignored);
    if (status != napi_ok) {
        ResolveBridgeError(call->requestId, -12, "ohos_dispatcher_throw");
        bool hasPendingException = false;
        if (napi_is_exception_pending(env, &hasPendingException) == napi_ok && hasPendingException) {
            napi_get_and_clear_last_exception(env, &ignored);
        }
    }
}

void TsfnFinalize(napi_env env, void* finalize_data, void* finalize_hint) {
    (void)env;
    (void)finalize_hint;
    auto* generation = static_cast<uint64_t*>(finalize_data);
    if (!generation) {
        return;
    }

    const uint64_t finalizedGeneration = *generation;
    delete generation;

    {
        std::lock_guard<std::mutex> lock(g_pluginBridgeMutex);
        if (finalizedGeneration != g_pluginDispatchGeneration.load()) {
            return;
        }
        g_pluginDispatchTsfn = nullptr;
    }
    LFNativeSender::getInstance().bindTarget(nullptr);
    LFNativeSender::getInstance().clearPending();
    {
        std::lock_guard<std::mutex> lock(g_inputQueueMutex);
        g_pendingInputEvents.clear();
    }
    LFEngine::getInstance().discardContext();
}

void DispatchMethodCallToArkTS(const LFMethodCall& call) {
    napi_threadsafe_function tsfn = nullptr;
    {
        std::lock_guard<std::mutex> lock(g_pluginBridgeMutex);
        tsfn = g_pluginDispatchTsfn;
    }
    if (!tsfn) {
        ResolveBridgeError(call.requestId, -11, "ohos_bridge_unavailable");
        return;
    }

    PendingMethodCall* pending = new PendingMethodCall();
    pending->requestId = call.requestId;
    pending->method = call.method;
    pending->args = call.args;
    napi_status status = napi_call_threadsafe_function(tsfn, pending, napi_tsfn_nonblocking);
    if (status != napi_ok) {
        delete pending;
        ResolveBridgeError(call.requestId, -13, "ohos_dispatch_enqueue_failed");
    }
}

void ApplyTextInputDelta(std::string_view previousText, std::string_view nextText) {
    size_t prefix = 0;
    const size_t commonLimit = std::min(previousText.size(), nextText.size());
    while (prefix < commonLimit && previousText[prefix] == nextText[prefix]) {
        ++prefix;
    }
    while (prefix > 0 &&
           prefix < previousText.size() &&
           (static_cast<unsigned char>(previousText[prefix]) & 0xC0U) == 0x80U) {
        --prefix;
    }

    size_t suffix = 0;
    while (suffix + prefix < previousText.size() &&
           suffix + prefix < nextText.size() &&
           previousText[previousText.size() - 1 - suffix] ==
                   nextText[nextText.size() - 1 - suffix]) {
        ++suffix;
    }
    while (suffix > 0 &&
           (static_cast<unsigned char>(
                    previousText[previousText.size() - suffix]) &
                    0xC0U) == 0x80U) {
        --suffix;
    }

    const std::string_view deleted = previousText.substr(
            prefix,
            previousText.size() - prefix - suffix);
    const size_t backspaceCount = LFGraphemeCount(deleted);
    for (size_t index = 0; index < backspaceCount; ++index) {
        LFEventDispatcher::getInstance().dispatchKeyEvent(
                LFKeyEventType::Down,
                LFKeyCode::Backspace);
        LFEventDispatcher::getInstance().dispatchKeyEvent(
                LFKeyEventType::Up,
                LFKeyCode::Backspace);
    }

    const std::string_view inserted = nextText.substr(
            prefix,
            nextText.size() - prefix - suffix);
    for (size_t offset = 0; offset < inserted.size();) {
        const unsigned char lead = static_cast<unsigned char>(inserted[offset]);
        uint32_t codepoint = lead;
        size_t length = 1;
        if ((lead & 0xE0U) == 0xC0U) {
            codepoint = lead & 0x1FU;
            length = 2;
        } else if ((lead & 0xF0U) == 0xE0U) {
            codepoint = lead & 0x0FU;
            length = 3;
        } else if ((lead & 0xF8U) == 0xF0U) {
            codepoint = lead & 0x07U;
            length = 4;
        }
        if (offset + length > inserted.size()) break;
        for (size_t index = 1; index < length; ++index) {
            codepoint = (codepoint << 6U) |
                    (static_cast<unsigned char>(inserted[offset + index]) &
                            0x3FU);
        }
        if (codepoint == '\r' || codepoint == '\n') {
            LFEventDispatcher::getInstance().dispatchKeyEvent(
                    LFKeyEventType::Down,
                    LFKeyCode::Enter);
            LFEventDispatcher::getInstance().dispatchKeyEvent(
                    LFKeyEventType::Up,
                    LFKeyCode::Enter);
        } else if (codepoint >= 32) {
            LFEventDispatcher::getInstance().dispatchCharInput(codepoint);
        }
        offset += length;
    }
}

void EnqueueInputEvent(PendingInputEvent event) {
    std::lock_guard<std::mutex> lock(g_inputQueueMutex);
    if (g_pendingInputEvents.size() >= 256) {
        g_pendingInputEvents.pop_front();
    }
    g_pendingInputEvents.push_back(std::move(event));
}

} // namespace

// 资源读取
std::vector<unsigned char> read_asset(const char* path) {
    if (!g_resMgr) return {};
    RawFile* file = OH_ResourceManager_OpenRawFile(g_resMgr, path);
    if (!file) return {};
    long len = OH_ResourceManager_GetRawFileSize(file);
    if (len <= 0) {
        OH_ResourceManager_CloseRawFile(file);
        return {};
    }
    std::vector<unsigned char> buf(static_cast<size_t>(len));
    size_t offset = 0;
    while (offset < buf.size()) {
        const long read = OH_ResourceManager_ReadRawFile(
                file,
                buf.data() + offset,
                buf.size() - offset
        );
        if (read <= 0) {
            break;
        }
        offset += static_cast<size_t>(read);
    }
    OH_ResourceManager_CloseRawFile(file);

    if (offset != buf.size()) {
        return {};
    }
    return buf;
}

void RenderThreadLoop() {
    // 初始化 EGL
    // 渲染线程
    EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr)) {
        return;
    }

    const EGLint attribs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
        EGL_STENCIL_SIZE, 8, // NanoVG 需要
        EGL_NONE
    };

    EGLConfig config;
    EGLint numConfigs = 0;
    if (!eglChooseConfig(display, attribs, &config, 1, &numConfigs) ||
        numConfigs <= 0) {
        eglTerminate(display);
        return;
    }

    // 创建 Surface 和 Context
    EGLSurface surface = eglCreateWindowSurface(display, config, (EGLNativeWindowType)g_window, nullptr);
    const EGLint ctxAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctxAttribs);
    if (surface == EGL_NO_SURFACE || context == EGL_NO_CONTEXT) {
        if (surface != EGL_NO_SURFACE) {
            eglDestroySurface(display, surface);
        }
        if (context != EGL_NO_CONTEXT) {
            eglDestroyContext(display, context);
        }
        eglTerminate(display);
        return;
    }

    // 绑定上下文到本线程
    if (!eglMakeCurrent(display, surface, surface, context)) {
        eglDestroyContext(display, context);
        eglDestroySurface(display, surface);
        eglTerminate(display);
        return;
    }

    // 初始化 Leaf 引擎
    if (g_resMgr) {
        leaf_init(read_asset);
        leaf_update_size(g_width, g_height, g_density);
        std::string js_code = "js_code";
        if (!js_code.empty()) {
            leaf_eval_js(js_code.c_str());
        }
    }

    // 渲染循环
    while (g_isRunning) {
        // 处理窗口大小变化
        if (g_isWindowChanged) {
            leaf_update_size(g_width, g_height, g_density);
            g_isWindowChanged = false;
        }

        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        // 渲染一帧
        leaf_render();

        // 交换缓冲区 (这一步通常会等待 VSync，控制帧率)
        eglSwapBuffers(display, surface);
    }

    // 清理
    leaf_shutdown();
    eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
    eglDestroyContext(display, context);
    eglDestroySurface(display, surface);
    eglTerminate(display);
}

// XComponent 回调

void OnSurfaceCreated(OH_NativeXComponent* component, void* window) {
    if (g_renderThread) {
        return;
    }

    g_window = (OHNativeWindow*)window;
    
    uint64_t w, h;
    OH_NativeXComponent_GetXComponentSize(component, window, &w, &h);
    
    g_width = (int)(w / g_density);
    g_height = (int)(h / g_density);
    g_isWindowChanged = true;
    
    // 启动渲染线程
    g_isRunning = true;
    g_renderThread = new std::thread(RenderThreadLoop);
}

void OnSurfaceChanged(OH_NativeXComponent* component, void* window) {
    uint64_t w, h;
    OH_NativeXComponent_GetXComponentSize(component, window, &w, &h);
    
    g_width = w / g_density;
    g_height = h / g_density;
    g_isWindowChanged = true;
}

void OnSurfaceDestroyed(OH_NativeXComponent* component, void* window) {
    // 停止线程
    g_isRunning = false;
    if (g_renderThread && g_renderThread->joinable()) {
        g_renderThread->join();
        delete g_renderThread;
        g_renderThread = nullptr;
    }

    {
        std::lock_guard<std::mutex> lock(g_pluginBridgeMutex);
        if (g_pluginDispatchTsfn != nullptr) {
            napi_release_threadsafe_function(g_pluginDispatchTsfn, napi_tsfn_release);
            g_pluginDispatchTsfn = nullptr;
        }
    }
    LFNativeSender::getInstance().bindTarget(nullptr);
    LFNativeSender::getInstance().clearPending();
}

void DispatchTouchEvent(OH_NativeXComponent* component, void* window) {
    OH_NativeXComponent_TouchEvent touchEvent;
    // 从组件中获取详细的触摸信息
    int32_t ret = OH_NativeXComponent_GetTouchEvent(component, window, &touchEvent);
    if (ret != OH_NATIVEXCOMPONENT_RESULT_SUCCESS) return;

    // 转换类型
    LFTouchEventType leafType;
    switch (touchEvent.type) {
        case OH_NATIVEXCOMPONENT_DOWN: leafType = LFTouchEventType::Down; break;
        case OH_NATIVEXCOMPONENT_UP: leafType = LFTouchEventType::Up; break;
        case OH_NATIVEXCOMPONENT_MOVE: leafType = LFTouchEventType::Move; break;
        case OH_NATIVEXCOMPONENT_CANCEL: leafType = LFTouchEventType::Cancel; break;
        default: return;
    }

    // 转换坐标 (Native 获取的也是物理像素)
    std::vector<LFTouchPoint> touches;
    std::vector<LFTouchID> changedIDs;
    double timestamp = LFEngine::getInstance().getElapsedTime();

    for (uint32_t i = 0; i < touchEvent.numPoints; i++) {
        LFTouchPoint tp;
        tp.id = touchEvent.touchPoints[i].id;
        tp.x = touchEvent.touchPoints[i].x / g_density; // 统一使用逻辑像素
        tp.y = touchEvent.touchPoints[i].y / g_density;
        tp.pressure = touchEvent.touchPoints[i].force;
        tp.timestamp = timestamp;
        touches.push_back(tp);

        if (leafType == LFTouchEventType::Move ||
            leafType == LFTouchEventType::Cancel) {
            changedIDs.push_back(tp.id);
        }
    }

    if (leafType == LFTouchEventType::Down || leafType == LFTouchEventType::Up) {
        for (uint32_t i = 0; i < touchEvent.numPoints; ++i) {
            if (touchEvent.touchPoints[i].id == touchEvent.id) {
                changedIDs.push_back(touchEvent.touchPoints[i].id);
                break;
            }
        }
        if (changedIDs.empty() && touchEvent.numPoints > 0) {
            changedIDs.push_back(touchEvent.touchPoints[touchEvent.numPoints - 1].id);
        }
    }

    if (changedIDs.empty()) {
        return;
    }

    PendingInputEvent pending;
    pending.inputType = PendingInputType::Touch;
    pending.touchType = leafType;
    pending.touches = std::move(touches);
    pending.changedIds = std::move(changedIDs);
    EnqueueInputEvent(std::move(pending));
}

extern "C" void leaf_process_pending_input() {
    if (g_clearTextInputFocusRequested.exchange(false)) {
        LFEventDispatcher::getInstance().clearFocus();
    }

    std::deque<PendingInputEvent> pendingEvents;
    {
        std::lock_guard<std::mutex> lock(g_inputQueueMutex);
        pendingEvents.swap(g_pendingInputEvents);
    }

    auto root = LFEngine::getInstance().getRoot();
    if (!root) {
        return;
    }

    for (const auto& event : pendingEvents) {
        switch (event.inputType) {
            case PendingInputType::Touch:
                LFEventDispatcher::getInstance().dispatchTouchEvent(
                        event.touchType,
                        event.touches,
                        event.changedIds,
                        root
                );
                break;
            case PendingInputType::TextDelta:
                ApplyTextInputDelta(event.previousText, event.nextText);
                break;
            case PendingInputType::Key:
                LFEventDispatcher::getInstance().dispatchKeyEvent(
                        event.keyType,
                        event.keyCode,
                        event.modifiers,
                        event.repeat
                );
                break;
        }
    }
}

EXTERN_C_START
static napi_value InitEngine(napi_env env, napi_callback_info info) {
    // 接收的参数数量
    size_t argc = 4; 
    napi_value args[argc];
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);

    if (argc > 0) {
        g_resMgr = OH_ResourceManager_InitNativeResourceManager(env, args[0]);
    }

    // 获取屏幕宽高和像素密度
    double density = 1.0;
    
    if (argc >= 2) {
        // 尝试解析 JS 传来的 number
        napi_status status = napi_get_value_double(env, args[1], &density);
        if (status == napi_ok) {
            g_density = (float)density;
            g_width = g_width / g_density;
            g_height = g_height / g_density;
            int w = g_width;
            int h = g_height;
            LF_LOGI("screen size initialized: width: %{public}d, height: %{public}d, density: %{public}f", w, h, density);
        }
    } else {
        LF_LOGI("argument missing");
    }

    return nullptr;
}

static napi_value RegisterPluginDispatcher(napi_env env, napi_callback_info info) {
    size_t argc = 1;
    napi_value args[1] = {nullptr};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc < 1) {
        return nullptr;
    }

    napi_valuetype type = napi_undefined;
    if (napi_typeof(env, args[0], &type) != napi_ok || type != napi_function) {
        return nullptr;
    }

    napi_value resourceName = nullptr;
    napi_create_string_utf8(env, "LeafPluginDispatcher", NAPI_AUTO_LENGTH, &resourceName);

    {
        std::lock_guard<std::mutex> lock(g_pluginBridgeMutex);
        if (g_pluginDispatchTsfn != nullptr) {
            napi_release_threadsafe_function(g_pluginDispatchTsfn, napi_tsfn_release);
            g_pluginDispatchTsfn = nullptr;
        }

        auto* generation =
                new uint64_t(g_pluginDispatchGeneration.fetch_add(1) + 1);
        napi_status status = napi_create_threadsafe_function(
                env,
                args[0],
                nullptr,
                resourceName,
                0,
                1,
                generation,
                TsfnFinalize,
                generation,
                CallPluginDispatcher,
                &g_pluginDispatchTsfn
        );
        if (status != napi_ok || g_pluginDispatchTsfn == nullptr) {
            delete generation;
            LFNativeSender::getInstance().bindTarget(nullptr);
            LFNativeSender::getInstance().clearPending();
            return nullptr;
        }
    }

    LFNativeSender::getInstance().bindTarget(DispatchMethodCallToArkTS);
    return nullptr;
}

static napi_value NotifyPluginResult(napi_env env, napi_callback_info info) {
    size_t argc = 6;
    napi_value args[6] = {nullptr};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc < 6) {
        return nullptr;
    }

    int32_t requestId = 0;
    bool ok = false;
    int32_t code = 0;
    bool canceled = false;

    napi_get_value_int32(env, args[0], &requestId);
    napi_get_value_bool(env, args[1], &ok);
    napi_get_value_int32(env, args[2], &code);
    napi_get_value_bool(env, args[3], &canceled);

    LFMethodResult result;
    result.requestId = requestId;
    result.ok = ok;
    result.code = code;
    result.canceled = canceled;
    result.data = ToStdString(env, args[4]);
    result.error = ToStdString(env, args[5]);
    LFNativeSender::getInstance().resolve(result);
    return nullptr;
}

static napi_value GetTextInputFocusRevision(
        napi_env env, napi_callback_info info) {
    const uint64_t revision =
            LFEventDispatcher::getInstance().getTextInputFocusRevision();
    napi_value result = nullptr;
    napi_create_double(env, static_cast<double>(revision), &result);
    return result;
}

static napi_value ClearTextInputFocus(
        napi_env env, napi_callback_info info) {
    (void)env;
    (void)info;
    g_clearTextInputFocusRequested.store(true);
    return nullptr;
}

static napi_value DispatchTextInputDelta(
        napi_env env, napi_callback_info info) {
    size_t argc = 2;
    napi_value args[2] = {nullptr, nullptr};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc < 2) {
        return nullptr;
    }

    PendingInputEvent event;
    event.inputType = PendingInputType::TextDelta;
    event.previousText = ToStdString(env, args[0]);
    event.nextText = ToStdString(env, args[1]);
    EnqueueInputEvent(std::move(event));
    return nullptr;
}

static napi_value DispatchTextInputKey(
        napi_env env, napi_callback_info info) {
    size_t argc = 4;
    napi_value args[4] = {nullptr, nullptr, nullptr, nullptr};
    napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
    if (argc < 4) {
        return nullptr;
    }

    int32_t type = 0;
    int32_t keyCode = 0;
    uint32_t modifiers = 0;
    bool repeat = false;
    napi_get_value_int32(env, args[0], &type);
    napi_get_value_int32(env, args[1], &keyCode);
    napi_get_value_uint32(env, args[2], &modifiers);
    napi_get_value_bool(env, args[3], &repeat);

    PendingInputEvent event;
    event.inputType = PendingInputType::Key;
    event.keyType = type == 1 ? LFKeyEventType::Up : LFKeyEventType::Down;
    event.keyCode = static_cast<LFKeyCode>(keyCode);
    event.modifiers = modifiers;
    event.repeat = repeat;
    EnqueueInputEvent(std::move(event));
    return nullptr;
}

static napi_value Pop(napi_env env, napi_callback_info info) {
    (void)info;
    bool handled = false;
    if (g_isRunning.load(std::memory_order_acquire)) {
        auto promise = std::make_shared<std::promise<bool>>();
        std::future<bool> future = promise->get_future();
        LFEngine::getInstance().addFrameTask([promise]() {
            auto navigator = std::dynamic_pointer_cast<LFNavigator>(
                    LFEngine::getInstance().getRoot());
            bool result = false;
            if (navigator) {
                if (navigator->isTransitioning()) {
                    result = true;
                } else if (navigator->getStackSize() > 1) {
                    navigator->pop(true);
                    result = true;
                }
            }
            promise->set_value(result);
            return false;
        });
        if (future.wait_for(std::chrono::milliseconds(200)) ==
                std::future_status::ready) {
            try {
                handled = future.get();
            } catch (const std::future_error&) {
                handled = false;
            }
        }
    }

    napi_value result = nullptr;
    napi_get_boolean(env, handled, &result);
    return result;
}

static napi_value Export(napi_env env, napi_value exports) {
    napi_property_descriptor desc[] = {
        {"initEngine", nullptr, InitEngine, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"registerPluginDispatcher", nullptr, RegisterPluginDispatcher, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"notifyPluginResult", nullptr, NotifyPluginResult, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"getTextInputFocusRevision", nullptr, GetTextInputFocusRevision, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"clearTextInputFocus", nullptr, ClearTextInputFocus, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"dispatchTextInputDelta", nullptr, DispatchTextInputDelta, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"dispatchTextInputKey", nullptr, DispatchTextInputKey, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"pop", nullptr, Pop, nullptr, nullptr, nullptr, napi_default, nullptr}
    };
    napi_define_properties(env, exports, 8, desc);

    napi_value exportInstance = nullptr;
    if (napi_get_named_property(env, exports, OH_NATIVE_XCOMPONENT_OBJ, &exportInstance) == napi_ok) {
        OH_NativeXComponent *nativeXComponent = nullptr;
        napi_unwrap(env, exportInstance, reinterpret_cast<void**>(&nativeXComponent));
        
        static OH_NativeXComponent_Callback callback;
        callback.OnSurfaceCreated = OnSurfaceCreated;
        callback.OnSurfaceChanged = OnSurfaceChanged;
        callback.OnSurfaceDestroyed = OnSurfaceDestroyed;
        callback.DispatchTouchEvent = DispatchTouchEvent;
        OH_NativeXComponent_RegisterCallback(nativeXComponent, &callback);
    }
    return exports;
}
EXTERN_C_END

static napi_module leafModule = {
    .nm_version = 1,
    .nm_flags = 0,
    .nm_filename = nullptr,
    .nm_register_func = Export,
    .nm_modname = "leaf_ohos", 
    .nm_priv = ((void*)0),
    .reserved = { 0 },
};

extern "C" __attribute__((constructor)) void RegisterLeafModule() {
    napi_module_register(&leafModule);
}
