if (NOT TARGET leaf-core)
    message(FATAL_ERROR "agent-client requires leaf-core target")
endif()

if (NOT TARGET markdown)
    message(FATAL_ERROR "agent-client requires markdown target")
endif()

set(AGENT_CLIENT_HTTPLIB_DIR
        ${CMAKE_CURRENT_SOURCE_DIR}/../koda_server/third_party/cpp-httplib)
if (NOT EXISTS "${AGENT_CLIENT_HTTPLIB_DIR}/httplib.h")
    message(FATAL_ERROR
            "agent-client requires third_party/cpp-httplib/httplib.h")
endif()

find_package(Threads REQUIRED)

set(KODA_SERVER_ARTIFACT STATIC CACHE STRING
        "Koda Server artifact type: EXECUTABLE, STATIC, or SHARED" FORCE)
if (LEAF_PLATFORM_DEF STREQUAL "ANDROID" OR
    LEAF_PLATFORM_DEF STREQUAL "IOS" OR
    LEAF_PLATFORM_DEF STREQUAL "OHOS" OR
    LEAF_PLATFORM_DEF STREQUAL "WEB")
    set(KODA_ENABLE_OPENSSL OFF CACHE BOOL
            "Build bundled OpenSSL support" FORCE)
endif()
add_subdirectory(
        ${CMAKE_CURRENT_SOURCE_DIR}/../koda_server
        ${CMAKE_BINARY_DIR}/koda_server_build
)
add_subdirectory(tools_plugin tools_plugin_build)
add_subdirectory(http_client_plugin http_client_plugin_build)
add_subdirectory(clipboard_plugin clipboard_plugin_build)

add_library(agent-client STATIC
        AgentClient.cpp
        MobileAgentClientApp.cpp
        model/AgentModels.cpp
        model/HashUtils.cpp
        model/JsonUtils.cpp
        network/HttplibNetworkClient.cpp
        transport/SseParser.cpp
        api/KodaServerApi.cpp
        server/KodaServerBackground.cpp
        state/AgentClientStore.cpp
        ui/AgentClientPage.cpp
        ui/AgentSettingsPanel.cpp
)

set_target_properties(agent-client PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(agent-client PRIVATE -Wno-deprecated-declarations)
endif()

target_include_directories(agent-client
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/api
        ${CMAKE_CURRENT_SOURCE_DIR}/model
        ${CMAKE_CURRENT_SOURCE_DIR}/network
        ${CMAKE_CURRENT_SOURCE_DIR}/transport
        ${CMAKE_CURRENT_SOURCE_DIR}/state
        ${CMAKE_CURRENT_SOURCE_DIR}/ui
        PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/server
        ${AGENT_CLIENT_HTTPLIB_DIR}
)

target_link_libraries(agent-client
        PUBLIC
        leaf-core
        markdown
        PRIVATE
        koda_server
        checkbox
        path-provider
        image-picker
        image-thumbnail
        clipboard-plugin
        tools-plugin
        http-client-plugin
        Threads::Threads
)
