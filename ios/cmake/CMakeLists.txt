cmake_minimum_required(VERSION 3.22.1)

project("leaf-native-ios" LANGUAGES C CXX OBJC OBJCXX)

set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if (NOT APPLE)
    message(FATAL_ERROR "leaf-native-ios can only be built on Apple toolchains")
endif()

set(LEAF_ROOT_DIR ${CMAKE_CURRENT_LIST_DIR}/../..)
set(LEAF_CORE_DIR ${LEAF_ROOT_DIR}/core)
set(APPLICATION_DIR ${LEAF_ROOT_DIR}/application)

# Reuse the same C++ module graph as other platforms.
set(LEAF_PLATFORM_DEF "IOS")
set(LEAF_USE_METAL ON)
add_compile_definitions(LEAF_USE_METAL=1 LEAF_PLATFORM_IOS=1)
add_subdirectory(${LEAF_CORE_DIR} leaf_core_build)
add_subdirectory(${APPLICATION_DIR} application_build)

add_custom_target(leaf-native-all
        DEPENDS
        leaf-core
        leaf-application
)
