if (NOT TARGET leaf-core)
    message(FATAL_ERROR "agent-client requires leaf-core target")
endif()

find_package(Threads REQUIRED)

add_library(agent-client STATIC
        model/AgentModels.cpp
        model/JsonUtils.cpp
        network/HttplibNetworkClient.cpp
        transport/SseParser.cpp
        api/EasyCodeApi.cpp
        state/AgentClientStore.cpp
)

set_target_properties(agent-client PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(agent-client
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_SOURCE_DIR}/api
        ${CMAKE_CURRENT_SOURCE_DIR}/model
        ${CMAKE_CURRENT_SOURCE_DIR}/network
        ${CMAKE_CURRENT_SOURCE_DIR}/transport
        ${CMAKE_CURRENT_SOURCE_DIR}/state
        PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/../../third_party/cpp-httplib
)

target_link_libraries(agent-client
        PUBLIC
        leaf-core
        PRIVATE
        Threads::Threads
)
