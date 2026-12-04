#ifndef LEAF_LFJNILIFECYCLE_H
#define LEAF_LFJNILIFECYCLE_H

#if defined(LEAF_PLATFORM_ANDROID)

#include <jni.h>

namespace LFJniLifecycle {

using Handler = void (*)(JNIEnv*);

void registerHandlers(Handler onLoad, Handler onUnload);
void notifyLoad(JNIEnv* env);
void notifyUnload(JNIEnv* env);

} // namespace LFJniLifecycle

#endif

#endif // LEAF_LFJNILIFECYCLE_H
