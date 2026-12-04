if (NOT TARGET koda_core)
    message(FATAL_ERROR "http-client-plugin requires koda_core")
endif()

if (LEAF_PLATFORM_DEF STREQUAL "MACOS")
    add_subdirectory(macos)
elseif (LEAF_PLATFORM_DEF STREQUAL "ANDROID")
    add_subdirectory(android)
elseif (LEAF_PLATFORM_DEF STREQUAL "IOS")
    add_subdirectory(ios)
else()
    message(FATAL_ERROR
            "http-client-plugin has no ${LEAF_PLATFORM_DEF} implementation")
endif()
