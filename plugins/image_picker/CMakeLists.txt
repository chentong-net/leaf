if (NOT TARGET leaf-core)
    message(FATAL_ERROR "image-picker requires leaf-core target")
endif()

if (LEAF_PLATFORM_DEF STREQUAL "MACOS")
    enable_language(OBJCXX)
    add_library(image-picker STATIC
            macos/LFImagePickerMacOS.mm
    )
    target_compile_options(image-picker PRIVATE -fobjc-arc)
    target_link_libraries(image-picker
            PRIVATE
            leaf-core
            "-framework AppKit"
            "-framework Foundation"
            "-framework ImageIO"
            "-framework PhotosUI"
            "-framework UniformTypeIdentifiers"
    )
else()
    add_library(image-picker STATIC
            LFImagePicker.cpp
    )
    target_link_libraries(image-picker PRIVATE leaf-core)
endif()

set_target_properties(image-picker PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(image-picker PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
