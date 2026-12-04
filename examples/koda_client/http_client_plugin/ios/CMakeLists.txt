add_library(http-client-plugin STATIC
        IOSHttpClient.mm
)

set_target_properties(http-client-plugin PROPERTIES POSITION_INDEPENDENT_CODE ON)
set_source_files_properties(IOSHttpClient.mm PROPERTIES
        COMPILE_FLAGS "-fobjc-arc"
)

target_include_directories(http-client-plugin
        PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}/..
)

target_link_libraries(http-client-plugin
        PUBLIC
        koda_core
        PRIVATE
        "-framework Foundation"
)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(http-client-plugin PRIVATE
            -Wall
            -Wextra
            -Wpedantic
    )
endif()
