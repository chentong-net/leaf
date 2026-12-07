if (NOT TARGET leaf-core)
    message(FATAL_ERROR "clipboard-plugin requires leaf-core target")
endif()

if (LEAF_PLATFORM_DEF STREQUAL "MACOS")
    enable_language(OBJCXX)
    add_library(clipboard-plugin STATIC
            macos/ClipboardPluginMacOS.mm
    )
    target_compile_options(clipboard-plugin PRIVATE -fobjc-arc)
    target_link_libraries(clipboard-plugin
            PRIVATE
            leaf-core
            "-framework AppKit"
            "-framework Foundation"
            "-framework ImageIO"
            "-framework UniformTypeIdentifiers"
    )
else()
    add_library(clipboard-plugin STATIC
            ClipboardPlugin.cpp
    )
    target_link_libraries(clipboard-plugin PRIVATE leaf-core)
endif()

set_target_properties(clipboard-plugin PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(clipboard-plugin
        PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(clipboard-plugin PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wno-deprecated-declarations
    )
endif()
