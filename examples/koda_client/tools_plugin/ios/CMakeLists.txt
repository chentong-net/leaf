add_library(tools-plugin STATIC
        SupportTools.cpp
)

set_target_properties(tools-plugin PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(tools-plugin
        PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}/..
)

target_link_libraries(tools-plugin
        PUBLIC
        koda_core
        PRIVATE
        koda_tools
)

if (CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(tools-plugin PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Wno-deprecated-declarations
    )
endif()
