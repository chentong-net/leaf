if (NOT TARGET leaf-core)
    message(FATAL_ERROR "agent-client requires leaf-core target")
endif()

if (NOT TARGET markdown)
    message(FATAL_ERROR "agent-client requires markdown target")
endif()

set(AGENT_CLIENT_HTTPLIB_DIR
        ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/cpp-httplib)
if (NOT EXISTS "${AGENT_CLIENT_HTTPLIB_DIR}/httplib.h")
    message(FATAL_ERROR
            "agent-client requires third_party/cpp-httplib/httplib.h")
endif()

find_package(Threads REQUIRED)

add_library(agent-client STATIC
        AgentClient.cpp
        model/AgentModels.cpp
        model/JsonUtils.cpp
        network/HttplibNetworkClient.cpp
        transport/SseParser.cpp
        api/KodaServerApi.cpp
        server/KodaServerProcess.cpp
        state/AgentClientStore.cpp
        ui/AgentClientPage.cpp
)

set_target_properties(agent-client PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(agent-client
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/api
        ${CMAKE_CURRENT_SOURCE_DIR}/model
        ${CMAKE_CURRENT_SOURCE_DIR}/network
        ${CMAKE_CURRENT_SOURCE_DIR}/server
        ${CMAKE_CURRENT_SOURCE_DIR}/transport
        ${CMAKE_CURRENT_SOURCE_DIR}/state
        ${CMAKE_CURRENT_SOURCE_DIR}/ui
        PRIVATE
        ${AGENT_CLIENT_HTTPLIB_DIR}
)

target_link_libraries(agent-client
        PUBLIC
        leaf-core
        markdown
        PRIVATE
        Threads::Threads
)
