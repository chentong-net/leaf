if (NOT TARGET leaf-core)
    message(FATAL_ERROR "koda-client requires leaf-core target")
endif()

if (NOT TARGET markdown)
    message(FATAL_ERROR "koda-client requires markdown target")
endif()

set(KODA_CLIENT_HTTPLIB_DIR
        ${CMAKE_CURRENT_SOURCE_DIR}/../koda_server/third_party/cpp-httplib)
if (NOT EXISTS "${KODA_CLIENT_HTTPLIB_DIR}/httplib.h")
    message(FATAL_ERROR
            "koda-client requires third_party/cpp-httplib/httplib.h")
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

add_library(koda-client STATIC
        KodaClient.cpp
        KodaClientRuntime.cpp
        KodaClientDesktop.cpp
        KodaClientMobile.cpp
        model/AgentModels.cpp
        model/HashUtils.cpp
        model/JsonUtils.cpp
        network/HttplibNetworkClient.cpp
        transport/SseParser.cpp
        api/KodaServerApi.cpp
        server/KodaServerBackground.cpp
        state/KodaClientStore.cpp
        ui/KodaClientPage.cpp
        ui/KodaClientConversation.cpp
        ui/KodaClientNavigation.cpp
        ui/KodaUI.cpp
        ui/KodaSettingsUI.cpp
        ui/AgentSettingsPanel.cpp
        ui/AgentPromptProfilesPanel.cpp
)

set_target_properties(koda-client PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(koda-client PRIVATE -Wno-deprecated-declarations)
endif()

target_include_directories(koda-client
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
        ${KODA_CLIENT_HTTPLIB_DIR}
)

target_link_libraries(koda-client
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
