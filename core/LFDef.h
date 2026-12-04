#ifndef LEAF_LFDEF_H
#define LEAF_LFDEF_H

#ifdef LEAF_PLATFORM_ANDROID
#include <GLES3/gl3.h>
#include <android/log.h>
#define LF_LOGI(...) __android_log_print(ANDROID_LOG_INFO, "Leaf", __VA_ARGS__)
#endif

#ifdef LEAF_PLATFORM_WEB
#include <GLES3/gl3.h>
#include <emscripten.h>
#define LF_LOGI(...) emscripten_log(EM_LOG_CONSOLE, "[Leaf]: " __VA_ARGS__)
#endif

#if defined(LEAF_PLATFORM_IOS)
#ifndef LEAF_USE_METAL
#include <OpenGLES/ES3/gl.h>
#include <OpenGLES/ES3/glext.h>
#endif
#include <cstdio>
#define LF_LOGI(...) printf("[Leaf]: " __VA_ARGS__); printf("\n")
#endif

#ifdef LEAF_USE_GL3
#include "glad.h"
#include <cstdio>
#define LF_LOGI(...) printf("[Leaf]: " __VA_ARGS__); printf("\n")
#endif

#ifdef LEAF_PLATFORM_OHOS
#include <ace/xcomponent/native_interface_xcomponent.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <hilog/log.h>
#define LF_LOGI(...) ((void)OH_LOG_Print(LOG_APP, LOG_INFO, 0x0000, "Leaf", __VA_ARGS__))
#endif

#include <string>
#include <vector>
#include <unordered_map>
#include <variant>
#include <functional>
#include <algorithm>
#include <memory>
#include <cmath>
#include <mutex>
#include <cstdio>
#include <chrono>
#include <cstdint>
#include <limits>
#include <initializer_list>
#include <map>
#include <type_traits>
#include <fstream>

#endif // LEAF_LFDEF_H
