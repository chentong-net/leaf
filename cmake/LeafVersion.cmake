function(leaf_resolve_application_version)
    set(project_root "${CMAKE_CURRENT_LIST_DIR}/..")
    set(resolved_version "")
    set(resolved_tag "")

    find_program(LEAF_GIT_EXECUTABLE NAMES git)
    if(LEAF_GIT_EXECUTABLE AND EXISTS "${project_root}/.git")
        execute_process(
                COMMAND "${LEAF_GIT_EXECUTABLE}"
                        -C "${project_root}"
                        describe --tags --abbrev=0
                        --match "v[0-9]*.[0-9]*.[0-9]*"
                RESULT_VARIABLE git_result
                OUTPUT_VARIABLE git_tag
                ERROR_QUIET
                OUTPUT_STRIP_TRAILING_WHITESPACE
        )
        if(git_result EQUAL 0 AND
           git_tag MATCHES "^v([0-9]+)\\.([0-9]+)\\.([0-9]+)$")
            math(EXPR next_patch "${CMAKE_MATCH_3} + 1")
            set(resolved_tag "${git_tag}")
            set(resolved_version
                    "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${next_patch}")
        endif()
    endif()

    if(resolved_version STREQUAL "")
        set(resolved_version "1.0.0")
    endif()

    set(LEAF_APPLICATION_VERSION "${resolved_version}" PARENT_SCOPE)
    set(LEAF_APPLICATION_VERSION_TAG "${resolved_tag}" PARENT_SCOPE)
endfunction()
