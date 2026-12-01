# Native stub library for the Android APK pipeline.
#   - Android (AGP externalNativeBuild): SHARED lib "heroes_stub" (JNI bridge included),
#     loaded from Java via System.loadLibrary("heroes_stub").
#   - Desktop (CI smoke job / local):   static lib + heroes_stub_test self-test binary.
cmake_minimum_required(VERSION 3.22.1)
project(heroes_stub CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(ANDROID)
    add_library(heroes_stub SHARED heroes_stub.cpp jni_bridge.cpp)
    target_compile_options(heroes_stub PRIVATE -Wall -Wextra)
else()
    add_library(heroes_stub STATIC heroes_stub.cpp)
    add_executable(heroes_stub_test native_stub_test.cpp)
    target_link_libraries(heroes_stub_test PRIVATE heroes_stub)
endif()
