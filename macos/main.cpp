#include "LFAppLaunch.h"
#include "LFClipboard.h"
#include "LFEngine.h"
#include "KodaServerBackground.h"
#include "render/nanovg/LFNanoVGRenderer.h"
#include "text/LFFont.h"

#include <GLFW/glfw3.h>

#include <csignal>
#include <filesystem>
#include <fstream>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include <mach-o/dyld.h>

#ifndef LEAF_APPLICATION_DISPLAY_NAME
#define LEAF_APPLICATION_DISPLAY_NAME "Leaf App"
#endif

namespace {

std::filesystem::path g_assetsRootDir;
volatile std::sig_atomic_t g_stopRequested = 0;
constexpr double kDiscreteWheelStepInLogicalPixels = 32.0;
constexpr double kPreciseWheelStepInLogicalPixels = 12.0;
constexpr double kActiveFrameInterval = 1.0 / 60.0;
constexpr double kIdlePollInterval = 0.05;

void requestStop(int) {
    g_stopRequested = 1;
}

bool hasArgument(int argc, char** argv, const char* expected) {
    for (int index = 1; index < argc; ++index) {
        if (std::string(argv[index]) == expected) return true;
    }
    return false;
}

std::filesystem::path getExecutableDir() {
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);

    std::string buffer(size, '\0');
    if (_NSGetExecutablePath(buffer.data(), &size) != 0) {
        return std::filesystem::current_path();
    }

    return std::filesystem::path(buffer.c_str()).parent_path();
}

std::filesystem::path resolveAssetPath(const std::string& assetPath) {
    const std::filesystem::path relative = std::filesystem::u8path(assetPath);
    if (relative.is_absolute()) {
        return relative;
    }

    if (!g_assetsRootDir.empty()) {
        const std::filesystem::path resolved = g_assetsRootDir / relative;
        if (std::filesystem::exists(resolved)) {
            return resolved;
        }
    }

    return relative;
}

std::string pathToUtf8(const std::filesystem::path& path) {
    return path.string();
}

void framebufferSizeCallback(GLFWwindow* window, int width, int height) {
    glViewport(0, 0, width, height);

    float xscale = 1.0f;
    float yscale = 1.0f;
    glfwGetWindowContentScale(window, &xscale, &yscale);

    LFEngine::getInstance().setWindowSize(
            static_cast<float>(width) / xscale,
            static_cast<float>(height) / yscale,
            xscale
    );
}

double getEngineTime() {
    return LFEngine::getInstance().getElapsedTime();
}

void dispatchMouseToEngine(
        LFTouchEventType type,
        GLFWwindow* window,
        double xpos,
        double ypos) {
    (void)window;

    LFTouchPoint point;
    point.id = 0;
    point.x = static_cast<float>(xpos);
    point.y = static_cast<float>(ypos);
    point.pressure = 1.0f;
    point.timestamp = getEngineTime();

    auto root = LFEngine::getInstance().getRoot();
    if (!root) {
        return;
    }

    const std::vector<LFTouchPoint> touches = {point};
    const std::vector<LFTouchID> changed = {0};
    LFEventDispatcher::getInstance().dispatchTouchEvent(type, touches, changed, root);
}

void mouseButtonCallback(GLFWwindow* window, int button, int action, int mods) {
    (void)mods;
    if (button != GLFW_MOUSE_BUTTON_LEFT) {
        return;
    }

    double xpos = 0.0;
    double ypos = 0.0;
    glfwGetCursorPos(window, &xpos, &ypos);

    const LFTouchEventType type =
            action == GLFW_PRESS ? LFTouchEventType::Down : LFTouchEventType::Up;
    dispatchMouseToEngine(type, window, xpos, ypos);
}

void cursorPositionCallback(GLFWwindow* window, double xpos, double ypos) {
    dispatchMouseToEngine(LFTouchEventType::Move, window, xpos, ypos);
}

void scrollCallback(GLFWwindow* window, double xoffset, double yoffset) {
    auto root = LFEngine::getInstance().getRoot();
    if (!root) return;

    double xpos = 0.0;
    double ypos = 0.0;
    glfwGetCursorPos(window, &xpos, &ypos);

    const bool precise = glfwWasLastScrollPrecise(window) == GLFW_TRUE;
    const double step = precise
            ? kPreciseWheelStepInLogicalPixels
            : kDiscreteWheelStepInLogicalPixels;

    LFEventDispatcher::getInstance().dispatchScrollEvent(
            static_cast<float>(xpos),
            static_cast<float>(ypos),
            static_cast<float>(xoffset * step),
            static_cast<float>(-yoffset * step),
            LFKeyModNone,
            root,
            precise ? LFScrollInputType::Precise : LFScrollInputType::Discrete
    );
}

uint32_t toLFKeyMods(int glfwMods) {
    uint32_t mods = LFKeyModNone;
    if (glfwMods & GLFW_MOD_SHIFT) mods |= LFKeyModShift;
    if (glfwMods & GLFW_MOD_CONTROL) mods |= LFKeyModCtrl;
    if (glfwMods & GLFW_MOD_ALT) mods |= LFKeyModAlt;
    if (glfwMods & GLFW_MOD_SUPER) mods |= LFKeyModSuper;
    return mods;
}

LFKeyCode toLFKeyCode(int key) {
    if (key >= GLFW_KEY_A && key <= GLFW_KEY_Z) {
        return static_cast<LFKeyCode>(
                static_cast<int>(LFKeyCode::KeyA) +
                (key - GLFW_KEY_A));
    }
    switch (key) {
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
            return LFKeyCode::Enter;
        case GLFW_KEY_TAB:
            return LFKeyCode::Tab;
        case GLFW_KEY_BACKSPACE:
            return LFKeyCode::Backspace;
        case GLFW_KEY_ESCAPE:
            return LFKeyCode::Escape;
        case GLFW_KEY_COMMA:
            return LFKeyCode::Comma;
        case GLFW_KEY_DELETE:
            return LFKeyCode::Delete;
        case GLFW_KEY_LEFT:
            return LFKeyCode::Left;
        case GLFW_KEY_RIGHT:
            return LFKeyCode::Right;
        case GLFW_KEY_UP:
            return LFKeyCode::Up;
        case GLFW_KEY_DOWN:
            return LFKeyCode::Down;
        case GLFW_KEY_HOME:
            return LFKeyCode::Home;
        case GLFW_KEY_END:
            return LFKeyCode::End;
        default:
            return LFKeyCode::Unknown;
    }
}

void keyCallback(GLFWwindow* window, int key, int scancode, int action, int mods) {
    (void)window;
    (void)scancode;

    const LFKeyCode keyCode = toLFKeyCode(key);
    const uint32_t lfMods = toLFKeyMods(mods);

    if (action == GLFW_PRESS || action == GLFW_REPEAT) {
        LFEventDispatcher::getInstance().dispatchKeyEvent(
                LFKeyEventType::Down,
                keyCode,
                lfMods,
                action == GLFW_REPEAT
        );
    } else if (action == GLFW_RELEASE) {
        LFEventDispatcher::getInstance().dispatchKeyEvent(
                LFKeyEventType::Up,
                keyCode,
                lfMods,
                false
        );
    }
}

void charCallback(GLFWwindow* window, unsigned int codepoint) {
    (void)window;
    LFEventDispatcher::getInstance().dispatchCharInput(codepoint);
}

} // namespace

int main(int argc, char** argv) {
    if (hasArgument(argc, argv, "--server")) {
        std::string error;
        (void)agent_client::startServerInBackground(error);
    }

    g_assetsRootDir = getExecutableDir() / "assets";
    if (!std::filesystem::exists(g_assetsRootDir)) {
        const std::string assetsRootUtf8 = pathToUtf8(g_assetsRootDir);
        LF_LOGI("Assets directory does not exist: %s", assetsRootUtf8.c_str());
    }

    if (!glfwInit()) {
        return -1;
    }

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);

    GLFWwindow* window = glfwCreateWindow(
            1080,
            760,
            LEAF_APPLICATION_DISPLAY_NAME,
            nullptr,
            nullptr
    );
    if (!window) {
        glfwTerminate();
        return -1;
    }
    glfwSetWindowSizeLimits(window, 840, 600, GLFW_DONT_CARE, GLFW_DONT_CARE);

    glfwMakeContextCurrent(window);
    LFClipboard::setHandlers(
            [window]() {
                const char* text = glfwGetClipboardString(window);
                return text ? std::string(text) : std::string();
            },
            [window](std::string_view text) {
                glfwSetClipboardString(
                        window,
                        std::string(text).c_str());
            });
    glfwSwapInterval(1);
    glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetCursorPosCallback(window, cursorPositionCallback);
    glfwSetScrollCallback(window, scrollCallback);
    glfwSetKeyCallback(window, keyCallback);
    glfwSetCharCallback(window, charCallback);
    std::signal(SIGINT, requestStop);
    std::signal(SIGTERM, requestStop);

    if (!gladLoadGLLoader(reinterpret_cast<GLADloadproc>(glfwGetProcAddress))) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    auto renderer = LFNanoVGRenderer::createOpenGL();
    if (!renderer) {
        glfwDestroyWindow(window);
        glfwTerminate();
        return -1;
    }

    LFEngine::getInstance().init(*renderer);
    LFEngine::getInstance().setTextInputCursorCallback([window](float x, float y, float lineHeight) {
        (void)lineHeight;
        glfwSetInputMethodCursorPos(window, static_cast<double>(x), static_cast<double>(y));
    });

    for (const LFBundledFont& font : kLFBundledFonts) {
        const std::filesystem::path fontPath =
                resolveAssetPath("fonts/" + std::string(font.fileName));
        const std::string fontPathUtf8 = pathToUtf8(fontPath);
        if (renderer->createFontFromFile(font.familyName, fontPathUtf8) == 0) {
            LF_LOGI("Failed to load font: %s", fontPathUtf8.c_str());
        }
    }

    LFResourceProvider::getInstance().setAssetLoader(
            [](const std::string& assetPath,
               std::function<void(std::shared_ptr<LFData>)> callback) {
                const std::filesystem::path fsPath = resolveAssetPath(assetPath);
                std::ifstream file(fsPath, std::ios::binary | std::ios::ate);
                if (!file.is_open()) {
                    callback(nullptr);
                    return;
                }

                const std::streamsize size = file.tellg();
                if (size <= 0) {
                    callback(nullptr);
                    return;
                }

                file.seekg(0, std::ios::beg);
                auto data = std::make_shared<LFData>();
                data->size = static_cast<size_t>(size);
                data->data = static_cast<unsigned char*>(malloc(data->size));

                if (file.read(reinterpret_cast<char*>(data->data), size)) {
                    callback(data);
                } else {
                    callback(nullptr);
                }
            }
    );

    LFEngine::getInstance().setRoot(createAppRoot());

    int width = 0;
    int height = 0;
    glfwGetFramebufferSize(window, &width, &height);
    framebufferSizeCallback(window, width, height);

    double lastFrameTime = glfwGetTime();
    while (!glfwWindowShouldClose(window)) {
        glfwWaitEventsTimeout(
                LFEngine::getInstance().hasPendingFrame()
                        ? kActiveFrameInterval
                        : kIdlePollInterval
        );

        if (g_stopRequested) {
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
        if (glfwWindowShouldClose(window)) {
            break;
        }

        const double frameTime = glfwGetTime();
        const float dt = static_cast<float>(std::clamp(frameTime - lastFrameTime, 0.0, 0.1));
        lastFrameTime = frameTime;

        LFEngine::getInstance().update(dt > 0.0f ? dt : 1.0f / 60.0f);
        if (LFEngine::getInstance().hasPendingFrame()) {
            renderer->clear(0x00000000);
            LFEngine::getInstance().render();
            glfwSwapBuffers(window);
        }
    }

    LFEngine::getInstance().shutdown();
    LFClipboard::setHandlers({}, {});
    renderer.reset();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
