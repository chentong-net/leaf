cmake_minimum_required(VERSION 3.22.1)

project("leaf-macos")

if(NOT APPLE)
    message(FATAL_ERROR "leaf-macos can only be built on macOS")
endif()

add_compile_definitions(LEAF_USE_GL3)

set(CMAKE_C_STANDARD 17)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(LEAF_CORE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../core)
set(APPLICATION_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../application)
set(DEPS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../third_party)
set(GLFW_DIR ${DEPS_DIR}/glfw)
set(KODA_SERVER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../examples/koda_server)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(${GLFW_DIR} glfw_build)

set(LEAF_PLATFORM_DEF "MACOS")
set(LEAF_USE_GL3 ON)
add_subdirectory(${LEAF_CORE_DIR} leaf_core_build)
add_subdirectory(${APPLICATION_DIR} application_build)
add_subdirectory(${KODA_SERVER_DIR} koda_server_build)

include_directories(
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${GLFW_DIR}/include
)

add_executable(leaf-macos
        main.cpp
)
add_dependencies(leaf-macos koda_server)
add_custom_command(TARGET leaf-macos POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "$<TARGET_FILE:koda_server>"
                "$<TARGET_FILE_DIR:leaf-macos>/koda_server"
        COMMENT "Copying Koda Server next to the application"
        VERBATIM
)

target_link_libraries(leaf-macos PRIVATE
        glfw
        leaf-application
)
if(DEFINED LEAF_APPLICATION_NAME AND
   DEFINED LEAF_APPLICATION_DISPLAY_NAME AND
   DEFINED LEAF_APPLICATION_ID)
    target_compile_definitions(leaf-macos PRIVATE
            "LEAF_APPLICATION_NAME=\"${LEAF_APPLICATION_NAME}\""
            "LEAF_APPLICATION_DISPLAY_NAME=\"${LEAF_APPLICATION_DISPLAY_NAME}\""
            "LEAF_APPLICATION_ID=\"${LEAF_APPLICATION_ID}\""
    )
endif()

set(LEAF_ASSETS_OUTPUT_DIR "$<TARGET_FILE_DIR:leaf-macos>/assets")
add_custom_target(leaf-macos-prepare-assets
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${LEAF_ASSETS_OUTPUT_DIR}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${LEAF_ASSETS_OUTPUT_DIR}"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${APPLICATION_DIR}/assets" "${LEAF_ASSETS_OUTPUT_DIR}"
        VERBATIM
        COMMENT "Preparing Leaf macOS assets"
)
add_dependencies(leaf-macos leaf-macos-prepare-assets)
