#pragma once

#if defined(__ANDROID__)

#include <jni.h>

namespace http_client_plugin {

bool initialize_android_http_client(JNIEnv* env);
void shutdown_android_http_client(JNIEnv* env);

}  // namespace http_client_plugin

#endif
