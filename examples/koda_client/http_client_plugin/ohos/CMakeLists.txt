add_library(http-client-plugin STATIC
        OHOSHttpClient.cpp
)

set_target_properties(http-client-plugin PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_include_directories(http-client-plugin
        PUBLIC
        ${CMAKE_CURRENT_LIST_DIR}/..
)

target_link_libraries(http-client-plugin
        PUBLIC
        koda_core
        PRIVATE
        leaf-core
)
