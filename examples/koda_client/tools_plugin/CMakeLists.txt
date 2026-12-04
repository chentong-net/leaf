if (NOT TARGET koda_core OR NOT TARGET koda_tools)
    message(FATAL_ERROR "tools-plugin requires koda_core and koda_tools targets")
endif()

if (LEAF_PLATFORM_DEF STREQUAL "MACOS")
    add_subdirectory(macos)
elseif (LEAF_PLATFORM_DEF STREQUAL "ANDROID")
    add_subdirectory(android)
elseif (LEAF_PLATFORM_DEF STREQUAL "IOS")
    add_subdirectory(ios)
else()
    message(FATAL_ERROR
            "tools-plugin has no ${LEAF_PLATFORM_DEF} implementation")
endif()
