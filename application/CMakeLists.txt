if (NOT TARGET leaf-core)
    message(FATAL_ERROR "leaf-application requires leaf-core target")
endif()

set(EXAMPLES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../examples)
set(PLUGINS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../plugins)

function(leaf_apply_business_platform_definition target)
    if (LEAF_PLATFORM_DEF STREQUAL "ANDROID")
        target_compile_definitions(${target} PRIVATE
                LEAF_PLATFORM_ANDROID=1
        )
    elseif (LEAF_PLATFORM_DEF STREQUAL "MACOS")
        target_compile_definitions(${target} PRIVATE
                LEAF_PLATFORM_MACOS=1
        )
    elseif (LEAF_PLATFORM_DEF STREQUAL "WINDOWS")
        target_compile_definitions(${target} PRIVATE
                LEAF_PLATFORM_WINDOWS=1
        )
    elseif (LEAF_PLATFORM_DEF STREQUAL "WEB")
        target_compile_definitions(${target} PRIVATE
                LEAF_PLATFORM_WEB=1
        )
    elseif (LEAF_PLATFORM_DEF STREQUAL "IOS")
        target_compile_definitions(${target} PRIVATE
                LEAF_PLATFORM_IOS=1
        )
    elseif (LEAF_PLATFORM_DEF STREQUAL "OHOS")
        target_compile_definitions(${target} PRIVATE
                LEAF_PLATFORM_OHOS=1
        )
    else()
        message(FATAL_ERROR
                "Unknown LEAF_PLATFORM_DEF for business target: ${LEAF_PLATFORM_DEF}")
    endif()
endfunction()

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

foreach(leaf_business_target IN ITEMS
        leaf-application
        agent-client
        tools-plugin
        http-client-plugin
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
)
    leaf_apply_business_platform_definition(${leaf_business_target})
endforeach()
