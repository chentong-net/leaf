if (NOT TARGET leaf-core)
    message(FATAL_ERROR "image-thumbnail requires leaf-core target")
endif()

if (LEAF_PLATFORM_DEF STREQUAL "MACOS")
    enable_language(OBJCXX)
    add_library(image-thumbnail STATIC
            macos/LFImageThumbnailMacOS.mm
    )
    target_compile_options(image-thumbnail PRIVATE -fobjc-arc)
    target_link_libraries(image-thumbnail
            PRIVATE
            leaf-core
            "-framework CoreGraphics"
            "-framework Foundation"
            "-framework ImageIO"
            "-framework UniformTypeIdentifiers"
    )
else()
    add_library(image-thumbnail STATIC
            LFImageThumbnail.cpp
    )
    target_link_libraries(image-thumbnail PRIVATE leaf-core)
endif()

set_target_properties(image-thumbnail PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(image-thumbnail PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
