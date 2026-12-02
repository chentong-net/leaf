if (NOT TARGET leaf-core)
    message(FATAL_ERROR "leaf-application requires leaf-core target")
endif()

set(EXAMPLES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../examples)
set(PLUGINS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../plugins)

add_subdirectory(${EXAMPLES_DIR}/my_profile my_profile_build)
add_subdirectory(${EXAMPLES_DIR}/component_lab component_lab_build)
add_subdirectory(${EXAMPLES_DIR}/reader_app reader_app_build)
add_subdirectory(${PLUGINS_DIR}/checkbox checkbox_build)
add_subdirectory(${PLUGINS_DIR}/file_picker file_picker_build)
add_subdirectory(${PLUGINS_DIR}/path_provider path_provider_build)
add_subdirectory(${PLUGINS_DIR}/i18n i18n_build)
add_subdirectory(${PLUGINS_DIR}/local_time local_time_build)
add_subdirectory(${PLUGINS_DIR}/radio_group radio_group_build)
add_subdirectory(${PLUGINS_DIR}/audio_player audio_player_build)
add_subdirectory(${PLUGINS_DIR}/markdown markdown_build)
add_subdirectory(${EXAMPLES_DIR}/markdown_app markdown_app_build)
add_subdirectory(${EXAMPLES_DIR}/koda_client koda_client_build)

add_library(leaf-application STATIC
        AppLaunch.cpp
)

set_target_properties(leaf-application PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(leaf-application
        PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(leaf-application
        PUBLIC
        leaf-core
        PRIVATE
        component-lab
        reader-app
        my-profile
        checkbox
        file-picker
        i18n
        local-time
        path-provider
        radio-group
        audio-player
        markdown
        markdown-app
        agent-client
)

if (LEAF_PLATFORM_DEF STREQUAL "MACOS")
    target_compile_definitions(leaf-application PUBLIC
            LEAF_APP_IMPLEMENTS_CMD_ARGS=1
    )
endif()

if (LEAF_PLATFORM_DEF STREQUAL "ANDROID")
    target_compile_definitions(leaf-application PRIVATE
            LEAF_PLATFORM_ANDROID=1
    )
elseif (LEAF_PLATFORM_DEF STREQUAL "MACOS")
    target_compile_definitions(leaf-application PRIVATE
            LEAF_PLATFORM_MACOS=1
    )
endif()
