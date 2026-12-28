#include "render/nanovg/LFNanoVGRenderer.h"

#include "LFDef.h"
#include "render/LFSceneRecorder.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <string>
#include <unordered_map>
#include <utility>

#include "nanovg.h"

#ifdef LEAF_USE_METAL
#include "nanovg_mtl.h"
#else
#if defined(LEAF_USE_GL3)
#define NANOVG_GL3_IMPLEMENTATION
#else
#define NANOVG_GLES3_IMPLEMENTATION
#endif
#include "nanovg_gl.h"
#endif

namespace {

NVGcontext* toContext(void* context) {
    return static_cast<NVGcontext*>(context);
}

NVGcolor toColor(uint32_t color) {
    return nvgRGBA(
        static_cast<unsigned char>((color >> 16) & 0xFF),
        static_cast<unsigned char>((color >> 8) & 0xFF),
        static_cast<unsigned char>(color & 0xFF),
        static_cast<unsigned char>((color >> 24) & 0xFF)
    );
}

LFFontHandle toFontHandle(int fontId) {
    return fontId >= 0 ? static_cast<LFFontHandle>(fontId) + 1 : 0;
}

int toFontId(LFFontHandle font) {
    return font > 0 ? static_cast<int>(font - 1) : -1;
}

constexpr LFFontHandle kFontChainHandleTag = LFFontHandle{1} << 63;

bool isFontChainHandle(LFFontHandle font) {
    return (font & kFontChainHandleTag) != 0;
}

LFFontHandle toFontChainHandle(size_t index) {
    return kFontChainHandleTag | static_cast<LFFontHandle>(index + 1);
}

size_t toFontChainIndex(LFFontHandle font) {
    return static_cast<size_t>(font & ~kFontChainHandleTag) - 1;
}

struct DecodedCodepoint {
    unsigned int value = 0xFFFD;
    const char* next = nullptr;
};

bool isUtf8Continuation(unsigned char byte) {
    return (byte & 0xC0) == 0x80;
}

DecodedCodepoint decodeUtf8(const char* current, const char* end) {
    const unsigned char first = static_cast<unsigned char>(*current);
    if (first < 0x80) {
        return {first, current + 1};
    }

    int length = 0;
    unsigned int value = 0;
    unsigned int minimum = 0;
    if ((first & 0xE0) == 0xC0) {
        length = 2;
        value = first & 0x1F;
        minimum = 0x80;
    } else if ((first & 0xF0) == 0xE0) {
        length = 3;
        value = first & 0x0F;
        minimum = 0x800;
    } else if ((first & 0xF8) == 0xF0) {
        length = 4;
        value = first & 0x07;
        minimum = 0x10000;
    } else {
        return {0xFFFD, current + 1};
    }

    if (end - current < length) {
        return {0xFFFD, current + 1};
    }
    for (int i = 1; i < length; ++i) {
        const unsigned char byte = static_cast<unsigned char>(current[i]);
        if (!isUtf8Continuation(byte)) {
            return {0xFFFD, current + 1};
        }
        value = (value << 6) | (byte & 0x3F);
    }
    if (value < minimum || value > 0x10FFFF ||
        (value >= 0xD800 && value <= 0xDFFF)) {
        return {0xFFFD, current + 1};
    }
    return {value, current + length};
}

LFTextureHandle toTextureHandle(int imageId) {
    return imageId > 0 ? static_cast<LFTextureHandle>(imageId) + 1 : 0;
}

int toImageId(LFTextureHandle texture) {
    return texture > 0 ? static_cast<int>(texture - 1) : 0;
}

int toNVGLineCap(LFStrokeCap cap) {
    switch (cap) {
        case LFStrokeCap::Round:
            return NVG_ROUND;
        case LFStrokeCap::Square:
            return NVG_SQUARE;
        case LFStrokeCap::Butt:
        default:
            return NVG_BUTT;
    }
}

#if defined(LEAF_PLATFORM_WEB)
constexpr const char* kWebCompositeVertexShader = R"(#version 300 es
in vec2 aPosition;
in vec2 aTextureCoordinate;
out vec2 vTextureCoordinate;
void main() {
    vTextureCoordinate = aTextureCoordinate;
    gl_Position = vec4(aPosition, 0.0, 1.0);
}
)";

constexpr const char* kWebCompositeFragmentShader = R"(#version 300 es
precision mediump float;
uniform sampler2D uSceneTexture;
in vec2 vTextureCoordinate;
out vec4 outColor;
void main() {
    outColor = texture(uSceneTexture, vTextureCoordinate);
}
)";

GLuint compileWebCompositeShader(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    if (shader == 0) {
        return 0;
    }

    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled == GL_TRUE) {
        return shader;
    }

    GLchar log[512] = {};
    GLsizei logLength = 0;
    glGetShaderInfoLog(shader, sizeof(log), &logLength, log);
    LF_LOGI("Failed to compile Web composite shader: %.*s", logLength, log);
    glDeleteShader(shader);
    return 0;
}

GLuint createWebCompositeProgram() {
    const GLuint vertexShader = compileWebCompositeShader(
        GL_VERTEX_SHADER,
        kWebCompositeVertexShader
    );
    const GLuint fragmentShader = compileWebCompositeShader(
        GL_FRAGMENT_SHADER,
        kWebCompositeFragmentShader
    );
    if (vertexShader == 0 || fragmentShader == 0) {
        if (vertexShader != 0) {
            glDeleteShader(vertexShader);
        }
        if (fragmentShader != 0) {
            glDeleteShader(fragmentShader);
        }
        return 0;
    }

    const GLuint program = glCreateProgram();
    if (program == 0) {
        glDeleteShader(vertexShader);
        glDeleteShader(fragmentShader);
        return 0;
    }

    glAttachShader(program, vertexShader);
    glAttachShader(program, fragmentShader);
    glBindAttribLocation(program, 0, "aPosition");
    glBindAttribLocation(program, 1, "aTextureCoordinate");
    glLinkProgram(program);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked == GL_TRUE) {
        return program;
    }

    GLchar log[512] = {};
    GLsizei logLength = 0;
    glGetProgramInfoLog(program, sizeof(log), &logLength, log);
    LF_LOGI("Failed to link Web composite program: %.*s", logLength, log);
    glDeleteProgram(program);
    return 0;
}
#endif

} // namespace

struct LFNanoVGRenderer::FrameState {
    LFSceneRecorder currentScene;
    LFSceneRecorder previousScene;
    bool recording = false;
    bool sceneTargetReady = false;
    uint32_t pendingClearColor = 0;
    float frameWidth = 0.0f;
    float frameHeight = 0.0f;
    float pixelRatio = 1.0f;

#ifdef LEAF_USE_METAL
    MNVGframebuffer* sceneFramebuffer = nullptr;
#else
    unsigned int defaultFramebuffer = 0;
    unsigned int sceneFramebuffer = 0;
    unsigned int sceneTexture = 0;
    unsigned int sceneStencilBuffer = 0;
#if defined(LEAF_PLATFORM_WEB)
    unsigned int compositeProgram = 0;
    unsigned int compositeVertexArray = 0;
    unsigned int compositeVertexBuffer = 0;
    int compositeTextureLocation = -1;
#endif
#endif
    int viewportWidth = 0;
    int viewportHeight = 0;
    int sceneWidth = 0;
    int sceneHeight = 0;

    void releaseGraphicsResources() {
#ifdef LEAF_USE_METAL
        if (sceneFramebuffer) {
            mnvgBindFramebuffer(nullptr);
            mnvgDeleteFramebuffer(sceneFramebuffer);
            sceneFramebuffer = nullptr;
        }
#else
        if (sceneFramebuffer != 0) {
            glDeleteFramebuffers(1, &sceneFramebuffer);
            sceneFramebuffer = 0;
        }
        if (sceneTexture != 0) {
            glDeleteTextures(1, &sceneTexture);
            sceneTexture = 0;
        }
        if (sceneStencilBuffer != 0) {
            glDeleteRenderbuffers(1, &sceneStencilBuffer);
            sceneStencilBuffer = 0;
        }
#endif
        sceneWidth = 0;
        sceneHeight = 0;
    }
};

struct LFNanoVGRenderer::FontState {
    struct Chain {
        std::vector<int> fontIds;
    };

    std::vector<Chain> chains;
    std::unordered_map<std::string, LFFontHandle> handlesByName;
};

LFNanoVGRenderer::LFNanoVGRenderer(void* context)
        : m_context(context),
          m_frameState(std::make_unique<FrameState>()),
          m_fontState(std::make_unique<FontState>()) {
}

LFNanoVGRenderer::~LFNanoVGRenderer() {
    if (!m_context) return;

#ifdef LEAF_USE_METAL
    mnvgWaitUntilCompleted(toContext(m_context));
    m_frameState->releaseGraphicsResources();
    nvgDeleteMTL(toContext(m_context));
#elif defined(LEAF_USE_GL3)
    m_frameState->releaseGraphicsResources();
    nvgDeleteGL3(toContext(m_context));
#else
    m_frameState->releaseGraphicsResources();
#if defined(LEAF_PLATFORM_WEB)
    if (m_frameState->compositeVertexBuffer != 0) {
        glDeleteBuffers(1, &m_frameState->compositeVertexBuffer);
    }
    if (m_frameState->compositeVertexArray != 0) {
        glDeleteVertexArrays(1, &m_frameState->compositeVertexArray);
    }
    if (m_frameState->compositeProgram != 0) {
        glDeleteProgram(m_frameState->compositeProgram);
    }
#endif
    nvgDeleteGLES3(toContext(m_context));
#endif
}

std::unique_ptr<LFRenderer> LFNanoVGRenderer::createOpenGL() {
#ifdef LEAF_USE_METAL
    return nullptr;
#else
    const int flags = NVG_ANTIALIAS | NVG_STENCIL_STROKES;
#if defined(LEAF_USE_GL3)
    NVGcontext* context = nvgCreateGL3(flags);
#else
    NVGcontext* context = nvgCreateGLES3(flags);
#endif
    if (!context) {
        return nullptr;
    }
    return std::unique_ptr<LFRenderer>(new LFNanoVGRenderer(context));
#endif
}

std::unique_ptr<LFRenderer> LFNanoVGRenderer::createMetal(void* nativeLayer) {
#ifdef LEAF_USE_METAL
    if (!nativeLayer) {
        return nullptr;
    }
    const int flags = NVG_ANTIALIAS | NVG_STENCIL_STROKES | NVG_TRIPLE_BUFFER;
    NVGcontext* context = nvgCreateMTL(nativeLayer, flags);
    if (!context) {
        return nullptr;
    }
    return std::unique_ptr<LFRenderer>(new LFNanoVGRenderer(context));
#else
    (void) nativeLayer;
    return nullptr;
#endif
}

void LFNanoVGRenderer::beginFrame(float width, float height, float pixelRatio) {
    NVGcontext* context = toContext(m_context);
    if (!context) return;

    const float safePixelRatio =
        std::isfinite(pixelRatio) && pixelRatio > 0.0f ? pixelRatio : 1.0f;
    const int framebufferWidth = std::max(
        1,
        static_cast<int>(std::lround(width * safePixelRatio))
    );
    const int framebufferHeight = std::max(
        1,
        static_cast<int>(std::lround(height * safePixelRatio))
    );

    m_frameState->frameWidth = width;
    m_frameState->frameHeight = height;
    m_frameState->pixelRatio = safePixelRatio;
#ifndef LEAF_USE_METAL
    GLint currentFramebuffer = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &currentFramebuffer);
    m_frameState->defaultFramebuffer = static_cast<unsigned int>(currentFramebuffer);
#endif
    m_frameState->viewportWidth = framebufferWidth;
    m_frameState->viewportHeight = framebufferHeight;
    m_frameState->currentScene.beginFrame(
        width,
        height,
        safePixelRatio,
        m_frameState->pendingClearColor
    );
    m_frameState->recording = true;
    m_frameState->sceneTargetReady =
        prepareSceneTarget(framebufferWidth, framebufferHeight);
#ifndef LEAF_USE_METAL
    if (!m_frameState->sceneTargetReady) {
        glBindFramebuffer(GL_FRAMEBUFFER, m_frameState->defaultFramebuffer);
        glViewport(0, 0, framebufferWidth, framebufferHeight);
    } else {
        glBindFramebuffer(GL_FRAMEBUFFER, m_frameState->sceneFramebuffer);
        glViewport(0, 0, m_frameState->sceneWidth, m_frameState->sceneHeight);
    }
#endif

    // 初始化布局阶段的 NanoVG 测量状态，当前帧的绘制命令仍由场景记录器收集。
    nvgBeginFrame(context, width, height, safePixelRatio);
    nvgCancelFrame(context);
}

void LFNanoVGRenderer::endFrame() {
    NVGcontext* context = toContext(m_context);
    if (!context) return;

    m_frameState->recording = false;
    if (!m_frameState->sceneTargetReady) {
#ifdef LEAF_USE_METAL
        mnvgBindFramebuffer(nullptr);
#endif
        clearScene(true, {});
        nvgBeginFrame(
            context,
            m_frameState->frameWidth,
            m_frameState->frameHeight,
            m_frameState->pixelRatio
        );
        m_frameState->currentScene.replay(
            *this,
            {0.0f, 0.0f, m_frameState->frameWidth, m_frameState->frameHeight}
        );
        nvgEndFrame(context);
        m_frameState->previousScene = LFSceneRecorder{};
        return;
    }

    const LFDamageRegion damage =
        m_frameState->currentScene.diff(m_frameState->previousScene);
    if (damage.rects.empty()) {
        std::swap(m_frameState->currentScene, m_frameState->previousScene);
        compositeScene();
        return;
    }

#ifdef LEAF_USE_METAL
    // A Metal pass uses one hardware scissor, so merge damage conservatively.
    LFDrawRect damageBounds = damage.rects.front();
    for (size_t index = 1; index < damage.rects.size(); ++index) {
        const LFDrawRect& rect = damage.rects[index];
        const float left = std::min(damageBounds.x, rect.x);
        const float top = std::min(damageBounds.y, rect.y);
        const float right = std::max(
            damageBounds.x + damageBounds.width,
            rect.x + rect.width
        );
        const float bottom = std::max(
            damageBounds.y + damageBounds.height,
            rect.y + rect.height
        );
        damageBounds = {
            left,
            top,
            right - left,
            bottom - top,
        };
    }

    mnvgBindFramebuffer(m_frameState->sceneFramebuffer);
    if (damage.full) {
        clearScene(true, {});
    } else {
        const float scale = m_frameState->pixelRatio;
        const int left = std::clamp(
            static_cast<int>(std::floor(damageBounds.x * scale)),
            0,
            m_frameState->sceneWidth
        );
        const int top = std::clamp(
            static_cast<int>(std::floor(damageBounds.y * scale)),
            0,
            m_frameState->sceneHeight
        );
        const int right = std::clamp(
            static_cast<int>(std::ceil((damageBounds.x + damageBounds.width) * scale)),
            left,
            m_frameState->sceneWidth
        );
        const int bottom = std::clamp(
            static_cast<int>(std::ceil((damageBounds.y + damageBounds.height) * scale)),
            top,
            m_frameState->sceneHeight
        );
        mnvgSetScissorRect(context, left, top, right - left, bottom - top);
    }

    nvgBeginFrame(
        context,
        m_frameState->frameWidth,
        m_frameState->frameHeight,
        m_frameState->pixelRatio
    );
    if (!damage.full) {
        clearScene(false, damageBounds);
    }
    m_frameState->currentScene.replay(
        *this,
        damage.full
            ? LFDrawRect{0.0f, 0.0f,
                         m_frameState->frameWidth, m_frameState->frameHeight}
            : damageBounds
    );
    nvgEndFrame(context);
    if (!damage.full) {
        mnvgClearScissorRect(context);
    }
    mnvgBindFramebuffer(nullptr);
#else
    if (damage.full) {
        clearScene(true, {});
        nvgBeginFrame(
            context,
            m_frameState->frameWidth,
            m_frameState->frameHeight,
            m_frameState->pixelRatio
        );
        m_frameState->currentScene.replay(
            *this,
            {0.0f, 0.0f, m_frameState->frameWidth, m_frameState->frameHeight}
        );
        nvgEndFrame(context);
    } else {
        for (const LFDrawRect& rect : damage.rects) {
            clearScene(false, rect);
            glViewport(0, 0, m_frameState->sceneWidth, m_frameState->sceneHeight);
            const float scale = m_frameState->pixelRatio;
            const int left = std::clamp(
                static_cast<int>(std::floor(rect.x * scale)),
                0,
                m_frameState->sceneWidth
            );
            const int top = std::clamp(
                static_cast<int>(std::floor(rect.y * scale)),
                0,
                m_frameState->sceneHeight
            );
            const int right = std::clamp(
                static_cast<int>(std::ceil((rect.x + rect.width) * scale)),
                left,
                m_frameState->sceneWidth
            );
            const int bottom = std::clamp(
                static_cast<int>(std::ceil((rect.y + rect.height) * scale)),
                top,
                m_frameState->sceneHeight
            );
            glEnable(GL_SCISSOR_TEST);
            glScissor(
                left,
                m_frameState->sceneHeight - bottom,
                right - left,
                bottom - top
            );
            nvgBeginFrame(
                context,
                m_frameState->frameWidth,
                m_frameState->frameHeight,
                m_frameState->pixelRatio
            );
            m_frameState->currentScene.replay(*this, rect);
            nvgEndFrame(context);
            glDisable(GL_SCISSOR_TEST);
        }
    }
#endif

    std::swap(m_frameState->currentScene, m_frameState->previousScene);
    compositeScene();
}

void LFNanoVGRenderer::clear(uint32_t color) {
    m_frameState->pendingClearColor = color;
}

bool LFNanoVGRenderer::supportsDeferredPresentation() const {
    return m_frameState->sceneTargetReady;
}

void LFNanoVGRenderer::presentLastFrame() {
    compositeScene();
}

bool LFNanoVGRenderer::prepareSceneTarget(int framebufferWidth, int framebufferHeight) {
#ifdef LEAF_USE_METAL
    if (framebufferWidth <= 0 || framebufferHeight <= 0) {
        return false;
    }
    if (m_frameState->sceneFramebuffer &&
        m_frameState->sceneWidth == framebufferWidth &&
        m_frameState->sceneHeight == framebufferHeight) {
        return true;
    }

    NVGcontext* context = toContext(m_context);
    mnvgWaitUntilCompleted(context);
    m_frameState->releaseGraphicsResources();
    m_frameState->sceneFramebuffer = mnvgCreateLayerFramebuffer(
        context,
        framebufferWidth,
        framebufferHeight,
        NVG_IMAGE_NEAREST
    );
    if (!m_frameState->sceneFramebuffer) {
        return false;
    }

    m_frameState->sceneWidth = framebufferWidth;
    m_frameState->sceneHeight = framebufferHeight;
    return true;
#else
    if (framebufferWidth <= 0 || framebufferHeight <= 0) {
        return false;
    }
    if (m_frameState->sceneFramebuffer != 0 &&
        m_frameState->sceneWidth == framebufferWidth &&
        m_frameState->sceneHeight == framebufferHeight) {
        return true;
    }

    m_frameState->releaseGraphicsResources();
    glGenTextures(1, &m_frameState->sceneTexture);
    glBindTexture(GL_TEXTURE_2D, m_frameState->sceneTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA8,
        framebufferWidth,
        framebufferHeight,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        nullptr
    );

    glGenRenderbuffers(1, &m_frameState->sceneStencilBuffer);
    glBindRenderbuffer(GL_RENDERBUFFER, m_frameState->sceneStencilBuffer);
    glRenderbufferStorage(
        GL_RENDERBUFFER,
        GL_DEPTH24_STENCIL8,
        framebufferWidth,
        framebufferHeight
    );

    glGenFramebuffers(1, &m_frameState->sceneFramebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m_frameState->sceneFramebuffer);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D,
        m_frameState->sceneTexture,
        0
    );
    glFramebufferRenderbuffer(
        GL_FRAMEBUFFER,
        GL_DEPTH_STENCIL_ATTACHMENT,
        GL_RENDERBUFFER,
        m_frameState->sceneStencilBuffer
    );

    const bool complete =
        glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, m_frameState->defaultFramebuffer);
    if (!complete) {
        m_frameState->releaseGraphicsResources();
        return false;
    }

    m_frameState->sceneWidth = framebufferWidth;
    m_frameState->sceneHeight = framebufferHeight;
    return true;
#endif
}

void LFNanoVGRenderer::clearScene(bool full, const LFDrawRect& damage) {
#ifndef LEAF_USE_METAL
    const uint32_t color = m_frameState->pendingClearColor;
    const float alpha = static_cast<float>((color >> 24) & 0xFF) / 255.0f;
    const float red = static_cast<float>((color >> 16) & 0xFF) / 255.0f;
    const float green = static_cast<float>((color >> 8) & 0xFF) / 255.0f;
    const float blue = static_cast<float>(color & 0xFF) / 255.0f;

    glDisable(GL_SCISSOR_TEST);
    glClearColor(red, green, blue, alpha);
    if (full) {
        glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        return;
    }

    const float scale = m_frameState->pixelRatio;
    const int height = m_frameState->sceneHeight > 0
        ? m_frameState->sceneHeight
        : m_frameState->viewportHeight;
    const int left = std::clamp(
        static_cast<int>(std::floor(damage.x * scale)),
        0,
        m_frameState->sceneWidth
    );
    const int top = std::clamp(
        static_cast<int>(std::floor(damage.y * scale)),
        0,
        height
    );
    const int right = std::clamp(
        static_cast<int>(std::ceil((damage.x + damage.width) * scale)),
        left,
        m_frameState->sceneWidth
    );
    const int bottom = std::clamp(
        static_cast<int>(std::ceil((damage.y + damage.height) * scale)),
        top,
        height
    );
    if (right <= left || bottom <= top) {
        return;
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor(left, height - bottom, right - left, bottom - top);
    glClear(GL_COLOR_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
#else
    NVGcontext* context = toContext(m_context);
    if (!context) return;

    if (full) {
        mnvgClearWithColor(context, toColor(m_frameState->pendingClearColor));
        return;
    }
    if (damage.width <= 0.0f || damage.height <= 0.0f) {
        return;
    }

    nvgSave(context);
    nvgResetTransform(context);
    nvgShapeAntiAlias(context, 0);
    nvgGlobalCompositeOperation(context, NVG_COPY);
    nvgBeginPath(context);
    nvgRect(
        context,
        0.0f,
        0.0f,
        m_frameState->frameWidth,
        m_frameState->frameHeight
    );
    nvgFillColor(context, toColor(m_frameState->pendingClearColor));
    nvgFill(context);
    nvgRestore(context);
#endif
}

void LFNanoVGRenderer::compositeScene() {
#ifndef LEAF_USE_METAL
    if (!m_frameState->sceneTargetReady) {
        return;
    }
#if defined(LEAF_PLATFORM_WEB)
    if (m_frameState->compositeProgram == 0) {
        m_frameState->compositeProgram = createWebCompositeProgram();
        if (m_frameState->compositeProgram == 0) {
            return;
        }

        m_frameState->compositeTextureLocation = glGetUniformLocation(
            m_frameState->compositeProgram,
            "uSceneTexture"
        );

        // VBO 按 (position.xy, textureCoordinate.xy) 交错存储矩形四个顶点的顶点坐标和纹理坐标。
        constexpr float vertices[] = {
            -1.0f, -1.0f, 0.0f, 0.0f,
             1.0f, -1.0f, 1.0f, 0.0f,
            -1.0f,  1.0f, 0.0f, 1.0f,
             1.0f,  1.0f, 1.0f, 1.0f,
        };

        glGenVertexArrays(1, &m_frameState->compositeVertexArray);
        glGenBuffers(1, &m_frameState->compositeVertexBuffer);
        glBindVertexArray(m_frameState->compositeVertexArray);
        glBindBuffer(GL_ARRAY_BUFFER, m_frameState->compositeVertexBuffer);
        glBufferData(
            GL_ARRAY_BUFFER,
            sizeof(vertices),
            vertices,
            GL_STATIC_DRAW
        );
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(
            0,
            2,
            GL_FLOAT,
            GL_FALSE,
            4 * sizeof(float),
            reinterpret_cast<const void*>(0)
        );
        glEnableVertexAttribArray(1);
        glVertexAttribPointer(
            1,
            2,
            GL_FLOAT,
            GL_FALSE,
            4 * sizeof(float),
            reinterpret_cast<const void*>(2 * sizeof(float))
        );
        glBindVertexArray(0);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
    glBindFramebuffer(GL_FRAMEBUFFER, m_frameState->defaultFramebuffer);
    glViewport(
        0,
        0,
        m_frameState->viewportWidth,
        m_frameState->viewportHeight
    );
    glUseProgram(m_frameState->compositeProgram);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_frameState->sceneTexture);
    glUniform1i(m_frameState->compositeTextureLocation, 0);
    glBindVertexArray(m_frameState->compositeVertexArray);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
#else
    glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_frameState->sceneFramebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_frameState->defaultFramebuffer);
    glBlitFramebuffer(
        0,
        0,
        m_frameState->sceneWidth,
        m_frameState->sceneHeight,
        0,
        0,
        m_frameState->viewportWidth,
        m_frameState->viewportHeight,
        GL_COLOR_BUFFER_BIT,
        GL_NEAREST
    );
    glBindFramebuffer(GL_FRAMEBUFFER, m_frameState->defaultFramebuffer);
    glViewport(
        0,
        0,
        m_frameState->viewportWidth,
        m_frameState->viewportHeight
    );
#endif
#else
    if (!m_frameState->sceneTargetReady || !m_frameState->sceneFramebuffer) {
        return;
    }

    NVGcontext* context = toContext(m_context);
    mnvgBindFramebuffer(nullptr);
    mnvgClearScissorRect(context);
    nvgBeginFrame(
        context,
        m_frameState->frameWidth,
        m_frameState->frameHeight,
        m_frameState->pixelRatio
    );
    nvgShapeAntiAlias(context, 0);
    nvgGlobalCompositeOperation(context, NVG_COPY);
    const NVGpaint paint = nvgImagePattern(
        context,
        0.0f,
        0.0f,
        m_frameState->frameWidth,
        m_frameState->frameHeight,
        0.0f,
        m_frameState->sceneFramebuffer->image,
        1.0f
    );
    nvgBeginPath(context);
    nvgRect(
        context,
        0.0f,
        0.0f,
        m_frameState->frameWidth,
        m_frameState->frameHeight
    );
    nvgFillPaint(context, paint);
    nvgFill(context);
    nvgEndFrame(context);
#endif
}

void LFNanoVGRenderer::pushState() {
    if (m_frameState->recording) {
        m_frameState->currentScene.pushState();
        return;
    }
    nvgSave(toContext(m_context));
}

void LFNanoVGRenderer::popState() {
    if (m_frameState->recording) {
        m_frameState->currentScene.popState();
        return;
    }
    nvgRestore(toContext(m_context));
}

void LFNanoVGRenderer::translate(float x, float y) {
    if (m_frameState->recording) {
        m_frameState->currentScene.translate(x, y);
        return;
    }
    nvgTranslate(toContext(m_context), x, y);
}

void LFNanoVGRenderer::rotate(float degrees) {
    if (m_frameState->recording) {
        m_frameState->currentScene.rotate(degrees);
        return;
    }
    nvgRotate(toContext(m_context), nvgDegToRad(degrees));
}

void LFNanoVGRenderer::scale(float x, float y) {
    if (m_frameState->recording) {
        m_frameState->currentScene.scale(x, y);
        return;
    }
    nvgScale(toContext(m_context), x, y);
}

void LFNanoVGRenderer::setOpacity(float opacity) {
    if (m_frameState->recording) {
        m_frameState->currentScene.setOpacity(opacity);
        return;
    }
    nvgGlobalAlpha(toContext(m_context), opacity);
}

void LFNanoVGRenderer::clipRect(const LFDrawRect& rect) {
    if (m_frameState->recording) {
        m_frameState->currentScene.clipRect(rect);
        return;
    }
    nvgIntersectScissor(
        toContext(m_context),
        rect.x,
        rect.y,
        rect.width,
        rect.height
    );
}

void LFNanoVGRenderer::drawRect(const LFDrawRect& rect, uint32_t color) {
    if (m_frameState->recording) {
        m_frameState->currentScene.drawRect(rect, color);
        return;
    }
    NVGcontext* context = toContext(m_context);
    nvgBeginPath(context);
    nvgRect(context, rect.x, rect.y, rect.width, rect.height);
    nvgFillColor(context, toColor(color));
    nvgFill(context);
}

void LFNanoVGRenderer::drawRoundedRect(const LFDrawRect& rect, float radius, uint32_t color) {
    if (radius <= 0.0f) {
        drawRect(rect, color);
        return;
    }

    if (m_frameState->recording) {
        m_frameState->currentScene.drawRoundedRect(rect, radius, color);
        return;
    }
    NVGcontext* context = toContext(m_context);
    nvgBeginPath(context);
    nvgRoundedRect(context, rect.x, rect.y, rect.width, rect.height, radius);
    nvgFillColor(context, toColor(color));
    nvgFill(context);
}

void LFNanoVGRenderer::strokeRect(const LFDrawRect& rect, uint32_t color, float width) {
    if (m_frameState->recording) {
        m_frameState->currentScene.strokeRect(rect, color, width);
        return;
    }
    NVGcontext* context = toContext(m_context);
    nvgBeginPath(context);
    nvgRect(context, rect.x, rect.y, rect.width, rect.height);
    nvgStrokeColor(context, toColor(color));
    nvgStrokeWidth(context, width);
    nvgStroke(context);
}

void LFNanoVGRenderer::strokeRoundedRect(const LFDrawRect& rect, float radius,
                                         uint32_t color, float width) {
    if (radius <= 0.0f) {
        strokeRect(rect, color, width);
        return;
    }

    if (m_frameState->recording) {
        m_frameState->currentScene.strokeRoundedRect(rect, radius, color, width);
        return;
    }
    NVGcontext* context = toContext(m_context);
    nvgBeginPath(context);
    nvgRoundedRect(context, rect.x, rect.y, rect.width, rect.height, radius);
    nvgStrokeColor(context, toColor(color));
    nvgStrokeWidth(context, width);
    nvgStroke(context);
}

void LFNanoVGRenderer::drawLine(float x1, float y1, float x2, float y2,
                                uint32_t color, float width, LFStrokeCap cap) {
    if (m_frameState->recording) {
        m_frameState->currentScene.drawLine(x1, y1, x2, y2, color, width, cap);
        return;
    }
    NVGcontext* context = toContext(m_context);
    nvgBeginPath(context);
    nvgMoveTo(context, x1, y1);
    nvgLineTo(context, x2, y2);
    nvgStrokeColor(context, toColor(color));
    nvgStrokeWidth(context, width);
    nvgLineCap(context, toNVGLineCap(cap));
    nvgStroke(context);
}

void LFNanoVGRenderer::setTextState(LFFontHandle font, float fontSize,
                                    float lineHeight, LFTextOrigin origin) {
    NVGcontext* context = toContext(m_context);
    nvgFontFaceId(context, primaryFontId(font));
    nvgFontSize(context, fontSize);
    nvgTextLineHeight(context, lineHeight);
    nvgTextAlign(
        context,
        NVG_ALIGN_LEFT |
        (origin == LFTextOrigin::Top ? NVG_ALIGN_TOP : NVG_ALIGN_BASELINE)
    );
}

void LFNanoVGRenderer::drawText(const LFTextDraw& text) {
    if (text.font == 0 || text.text.empty()) return;

    if (m_frameState->recording) {
        m_frameState->currentScene.drawText(text);
        return;
    }
    NVGcontext* context = toContext(m_context);
    const int primaryFont = primaryFontId(text.font);
    if (primaryFont < 0) return;
    const std::vector<FontRun> runs = buildFontRuns(text.font, text.text);
    if (runs.empty()) return;

    nvgFillColor(context, toColor(text.color));
    if (runs.size() == 1 && runs.front().fontId == primaryFont) {
        setTextState(text.font, text.fontSize, text.lineHeight, text.origin);
        if (text.italic) {
            nvgSave(context);
            nvgTranslate(context, text.x, text.y);
            nvgTransform(context, 1.0f, 0.0f, -0.18f, 1.0f, 0.0f, 0.0f);
            nvgText(context, 0.0f, 0.0f,
                    text.text.data(), text.text.data() + text.text.size());
            nvgRestore(context);
        } else {
            nvgText(context, text.x, text.y,
                    text.text.data(), text.text.data() + text.text.size());
        }
        return;
    }

    float baselineOffset = 0.0f;
    if (text.origin == LFTextOrigin::Top) {
        baselineOffset = measureFontMetrics(
                text.font, text.fontSize, text.lineHeight).ascender;
    }

    float originX = text.x;
    float originY = text.y;
    if (text.italic) {
        nvgSave(context);
        nvgTranslate(context, text.x, text.y);
        nvgTransform(context, 1.0f, 0.0f, -0.18f, 1.0f, 0.0f, 0.0f);
        originX = 0.0f;
        originY = 0.0f;
    }

    nvgFontSize(context, text.fontSize);
    nvgTextLineHeight(context, text.lineHeight);
    nvgTextAlign(context, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
    const float baselineY = originY + baselineOffset;
    float cursorX = originX;
    for (const FontRun& run : runs) {
        nvgFontFaceId(context, run.fontId);
        cursorX = nvgText(context, cursorX, baselineY, run.begin, run.end);
    }

    if (text.italic) {
        nvgRestore(context);
    }
}

void LFNanoVGRenderer::drawImage(const LFImageDraw& image) {
    if (image.texture == 0 || image.imageRect.width <= 0.0f ||
        image.imageRect.height <= 0.0f || image.clipRect.width <= 0.0f ||
        image.clipRect.height <= 0.0f) {
        return;
    }

    if (m_frameState->recording) {
        m_frameState->currentScene.drawImage(image);
        return;
    }
    NVGcontext* context = toContext(m_context);
    const NVGpaint paint = nvgImagePattern(
        context,
        image.imageRect.x,
        image.imageRect.y,
        image.imageRect.width,
        image.imageRect.height,
        0.0f,
        toImageId(image.texture),
        1.0f
    );

    nvgBeginPath(context);
    if (image.radius > 0.0f) {
        nvgRoundedRect(
            context,
            image.clipRect.x,
            image.clipRect.y,
            image.clipRect.width,
            image.clipRect.height,
            image.radius
        );
    } else {
        nvgRect(
            context,
            image.clipRect.x,
            image.clipRect.y,
            image.clipRect.width,
            image.clipRect.height
        );
    }
    nvgFillPaint(context, paint);
    nvgFill(context);
}

void LFNanoVGRenderer::drawShadow(const LFShadowDraw& shadow) {
    if (((shadow.color >> 24) & 0xFF) == 0) return;

    if (m_frameState->recording) {
        m_frameState->currentScene.drawShadow(shadow);
        return;
    }
    const float blur = shadow.blur;
    const float spread = shadow.spread;
    const float x = shadow.rect.x - spread;
    const float y = shadow.rect.y - spread;
    const float width = shadow.rect.width + spread * 2.0f;
    const float height = shadow.rect.height + spread * 2.0f;

    NVGcontext* context = toContext(m_context);
    const NVGpaint paint = nvgBoxGradient(
        context,
        shadow.offsetX,
        shadow.offsetY + 2.0f,
        shadow.rect.width,
        shadow.rect.height,
        shadow.radius,
        blur,
        toColor(shadow.color),
        nvgRGBA(0, 0, 0, 0)
    );

    nvgBeginPath(context);
    nvgRect(context, x - blur, y - blur,
            width + blur * 2.0f, height + blur * 2.0f);
    nvgRoundedRect(
        context,
        shadow.rect.x,
        shadow.rect.y,
        shadow.rect.width,
        shadow.rect.height,
        shadow.radius
    );
    nvgPathWinding(context, NVG_HOLE);
    nvgFillPaint(context, paint);
    nvgFill(context);
}

LFFontHandle LFNanoVGRenderer::createFontFromFile(const std::string& name,
                                                  const std::string& path) {
    return toFontHandle(nvgCreateFont(toContext(m_context), name.c_str(), path.c_str()));
}

LFFontHandle LFNanoVGRenderer::createFontFromMemory(const std::string& name,
                                                    const void* data,
                                                    size_t size,
                                                    bool copyData) {
    if (!data || size == 0 || size > static_cast<size_t>(std::numeric_limits<int>::max())) {
        return 0;
    }

    unsigned char* fontData = nullptr;
    int freeData = 0;
    if (copyData) {
        fontData = static_cast<unsigned char*>(malloc(size));
        if (!fontData) return 0;
        memcpy(fontData, data, size);
        freeData = 1;
    } else {
        fontData = const_cast<unsigned char*>(static_cast<const unsigned char*>(data));
    }

    const int fontId = nvgCreateFontMem(
        toContext(m_context),
        name.c_str(),
        fontData,
        static_cast<int>(size),
        freeData
    );
    if (fontId < 0 && copyData) {
        free(fontData);
    }
    return toFontHandle(fontId);
}

LFFontHandle LFNanoVGRenderer::findFont(std::string_view name) {
    if (!m_context || name.empty()) {
        return 0;
    }
    const std::string fontName(name);
    const auto chain = m_fontState->handlesByName.find(fontName);
    if (chain != m_fontState->handlesByName.end()) {
        return chain->second;
    }
    return toFontHandle(nvgFindFont(toContext(m_context), fontName.c_str()));
}

LFFontHandle LFNanoVGRenderer::createFontChain(
        const std::string& name,
        const std::vector<std::string>& fontNames) {
    NVGcontext* context = toContext(m_context);
    if (!context || name.empty() || fontNames.empty()) {
        return 0;
    }

    std::vector<int> fontIds;
    fontIds.reserve(fontNames.size());
    for (const std::string& fontName : fontNames) {
        const int fontId = nvgFindFont(context, fontName.c_str());
        if (fontId < 0) {
            return 0;
        }
        fontIds.push_back(fontId);
    }

    const auto existing = m_fontState->handlesByName.find(name);
    if (existing != m_fontState->handlesByName.end()) {
        m_fontState->chains[toFontChainIndex(existing->second)].fontIds =
                std::move(fontIds);
        return existing->second;
    }

    const LFFontHandle handle = toFontChainHandle(m_fontState->chains.size());
    m_fontState->chains.push_back({std::move(fontIds)});
    m_fontState->handlesByName.emplace(name, handle);
    return handle;
}

int LFNanoVGRenderer::primaryFontId(LFFontHandle font) const {
    if (!m_context || font == 0) {
        return -1;
    }
    if (!isFontChainHandle(font)) {
        return toFontId(font);
    }

    const size_t index = toFontChainIndex(font);
    if (index >= m_fontState->chains.size() ||
        m_fontState->chains[index].fontIds.empty()) {
        return -1;
    }
    return m_fontState->chains[index].fontIds.front();
}

std::vector<LFNanoVGRenderer::FontRun> LFNanoVGRenderer::buildFontRuns(
        LFFontHandle font,
        std::string_view text) const {
    std::vector<FontRun> runs;
    NVGcontext* context = toContext(m_context);
    if (!context || font == 0 || text.empty()) {
        return runs;
    }

    if (!isFontChainHandle(font)) {
        runs.push_back({text.data(), text.data() + text.size(), toFontId(font)});
        return runs;
    }

    const size_t index = toFontChainIndex(font);
    if (index >= m_fontState->chains.size()) {
        return runs;
    }
    const std::vector<int>& fontIds = m_fontState->chains[index].fontIds;
    if (fontIds.empty()) {
        return runs;
    }

    const char* current = text.data();
    const char* const end = text.data() + text.size();
    while (current < end) {
        const DecodedCodepoint decoded = decodeUtf8(current, end);
        int selectedFontId = fontIds.front();
        for (const int fontId : fontIds) {
            if (nvgFontHasGlyphId(context, fontId, static_cast<int>(decoded.value))) {
                selectedFontId = fontId;
                break;
            }
        }

        if (!runs.empty() && runs.back().fontId == selectedFontId) {
            runs.back().end = decoded.next;
        } else {
            runs.push_back({current, decoded.next, selectedFontId});
        }
        current = decoded.next;
    }
    return runs;
}

LFFontMetrics LFNanoVGRenderer::measureFontMetrics(LFFontHandle font,
                                                   float fontSize,
                                                   float lineHeight) {
    LFFontMetrics metrics;
    NVGcontext* context = toContext(m_context);
    if (!context || font == 0) return metrics;

    nvgSave(context);
    setTextState(font, fontSize, lineHeight, LFTextOrigin::Top);
    nvgTextMetrics(context, &metrics.ascender, &metrics.descender, &metrics.lineHeight);
    nvgRestore(context);
    return metrics;
}

LFTextBounds LFNanoVGRenderer::measureTextInkBounds(LFFontHandle font,
                                                    float fontSize,
                                                    float lineHeight,
                                                    std::string_view text) {
    LFTextBounds result;
    NVGcontext* context = toContext(m_context);
    if (!context || font == 0 || text.empty()) return result;
    const int primaryFont = primaryFontId(font);
    if (primaryFont < 0) return result;
    const std::vector<FontRun> runs = buildFontRuns(font, text);
    if (runs.empty()) return result;

    if (runs.size() == 1 && runs.front().fontId == primaryFont) {
        float bounds[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        nvgSave(context);
        setTextState(font, fontSize, lineHeight, LFTextOrigin::Top);
        result.advance = nvgTextInkBounds(
            context,
            0.0f,
            0.0f,
            text.data(),
            text.data() + text.size(),
            bounds
        );
        result.minX = bounds[0];
        result.minY = bounds[1];
        result.maxX = bounds[2];
        result.maxY = bounds[3];
        nvgRestore(context);
        return result;
    }

    const LFFontMetrics metrics = measureFontMetrics(font, fontSize, lineHeight);
    const float baselineY = metrics.ascender;
    float cursorX = 0.0f;
    float minX = std::numeric_limits<float>::infinity();
    float minY = std::numeric_limits<float>::infinity();
    float maxX = -std::numeric_limits<float>::infinity();
    float maxY = -std::numeric_limits<float>::infinity();

    nvgSave(context);
    nvgFontSize(context, fontSize);
    nvgTextLineHeight(context, lineHeight);
    nvgTextAlign(context, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
    for (const FontRun& run : runs) {
        float bounds[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        nvgFontFaceId(context, run.fontId);
        const float advance = nvgTextInkBounds(
                context, cursorX, baselineY, run.begin, run.end, bounds);
        minX = std::min(minX, bounds[0]);
        minY = std::min(minY, bounds[1]);
        maxX = std::max(maxX, bounds[2]);
        maxY = std::max(maxY, bounds[3]);
        cursorX += advance;
    }
    nvgRestore(context);

    result.advance = cursorX;
    result.minX = minX;
    result.minY = minY;
    result.maxX = maxX;
    result.maxY = maxY;
    return result;
}

LFTextBounds LFNanoVGRenderer::measureTextBounds(LFFontHandle font,
                                                 float fontSize,
                                                 LFTextOrigin origin,
                                                 std::string_view text) {
    LFTextBounds result;
    NVGcontext* context = toContext(m_context);
    if (!context || font == 0 || text.empty()) return result;
    const int primaryFont = primaryFontId(font);
    if (primaryFont < 0) return result;
    const std::vector<FontRun> runs = buildFontRuns(font, text);
    if (runs.empty()) return result;

    if (runs.size() == 1 && runs.front().fontId == primaryFont) {
        float bounds[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        nvgSave(context);
        setTextState(font, fontSize, 1.0f, origin);
        result.advance = nvgTextBounds(
            context,
            0.0f,
            0.0f,
            text.data(),
            text.data() + text.size(),
            bounds
        );
        result.minX = bounds[0];
        result.minY = bounds[1];
        result.maxX = bounds[2];
        result.maxY = bounds[3];
        nvgRestore(context);
        return result;
    }

    const LFFontMetrics metrics = measureFontMetrics(font, fontSize, 1.0f);
    const float baselineY = origin == LFTextOrigin::Top ? metrics.ascender : 0.0f;
    float cursorX = 0.0f;
    float minX = std::numeric_limits<float>::infinity();
    float maxX = -std::numeric_limits<float>::infinity();

    nvgSave(context);
    nvgFontSize(context, fontSize);
    nvgTextLineHeight(context, 1.0f);
    nvgTextAlign(context, NVG_ALIGN_LEFT | NVG_ALIGN_BASELINE);
    for (const FontRun& run : runs) {
        float bounds[4] = {0.0f, 0.0f, 0.0f, 0.0f};
        nvgFontFaceId(context, run.fontId);
        const float advance = nvgTextInkBounds(
                context, cursorX, baselineY, run.begin, run.end, bounds);
        minX = std::min(minX, bounds[0]);
        maxX = std::max(maxX, bounds[2]);
        cursorX += advance;
    }
    nvgRestore(context);

    result.advance = cursorX;
    result.minX = minX;
    result.maxX = maxX;
    result.minY = origin == LFTextOrigin::Top ? 0.0f : -metrics.ascender;
    result.maxY = result.minY + metrics.lineHeight;
    return result;
}

LFTextureHandle LFNanoVGRenderer::createTextureFromMemory(const void* data, size_t size) {
    if (!data || size == 0 || size > static_cast<size_t>(std::numeric_limits<int>::max())) {
        return 0;
    }
    const int imageId = nvgCreateImageMem(
        toContext(m_context),
        0,
        const_cast<unsigned char*>(static_cast<const unsigned char*>(data)),
        static_cast<int>(size)
    );
    return toTextureHandle(imageId);
}

LFTextureHandle LFNanoVGRenderer::createTexture(int width, int height,
                                                uintptr_t* nativeTexture) {
    if (nativeTexture) {
        *nativeTexture = 0;
    }
    if (width <= 0 || height <= 0) return 0;

#ifdef LEAF_USE_METAL
    return 0;
#else
    GLuint texture = 0;
    GLint previousTexture = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);
    glGenTextures(1, &texture);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA,
        width,
        height,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        nullptr
    );
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
    if (texture == 0) return 0;

    int imageId = 0;
#if defined(LEAF_USE_GL3)
    imageId = nvglCreateImageFromHandleGL3(
        toContext(m_context), texture, width, height, 0);
#else
    imageId = nvglCreateImageFromHandleGLES3(
        toContext(m_context), texture, width, height, 0);
#endif
    if (imageId <= 0) {
        glDeleteTextures(1, &texture);
        return 0;
    }

    if (nativeTexture) {
        *nativeTexture = static_cast<uintptr_t>(texture);
    }
    return toTextureHandle(imageId);
#endif
}

void LFNanoVGRenderer::releaseTexture(LFTextureHandle texture) {
    const int imageId = toImageId(texture);
    if (imageId <= 0 || !m_context) return;
    nvgDeleteImage(toContext(m_context), imageId);
}
