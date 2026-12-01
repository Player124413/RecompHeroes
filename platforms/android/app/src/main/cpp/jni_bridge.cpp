// JNI bridge between NativeBridge.kt/java and the native stub.
// Compiled only for Android (see CMakeLists.txt); needs <jni.h> from the NDK.
#include <jni.h>

#include <string>

namespace heroes::stub {
std::string status_line();
}

extern "C" JNIEXPORT jstring JNICALL
Java_com_recompheroes_sonic_NativeBridge_nativeStatus(JNIEnv* env, jobject /*thiz*/) {
    const std::string line = heroes::stub::status_line();
    return env->NewStringUTF(line.c_str());
}
