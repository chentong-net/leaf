cmake_minimum_required(VERSION 3.22.1)

project("leaf-android")

set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(LEAF_CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../core)
set(APPLICATION_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../application)
set(KODA_SERVER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../examples/koda_server)
set(KODA_CLIENT_HTTP_CLIENT_PLUGIN_DIR
        ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../examples/koda_client/http_client_plugin)

set(LEAF_PLATFORM_DEF "ANDROID")
add_subdirectory(${LEAF_CORE_DIR} leaf_core_build)
set(KODA_SERVER_ARTIFACT STATIC CACHE STRING
        "Koda Server artifact type: EXECUTABLE, STATIC, or SHARED" FORCE)
add_subdirectory(${KODA_SERVER_DIR} koda_server_build)
add_subdirectory(${APPLICATION_DIR} application_build)

include_directories(
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${KODA_CLIENT_HTTP_CLIENT_PLUGIN_DIR}
)

add_library(${CMAKE_PROJECT_NAME} SHARED
        leaf_engine_jni.cpp
        engine_bridge.cpp
)

target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE
        leaf-application
        GLESv3
        android
        atomic
        log
        m
)
