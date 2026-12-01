set(MANO_DIST_DIR "${CMAKE_BINARY_DIR}/dist")

function(mano_dist_configure_target target)
    set_target_properties(
        ${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${MANO_DIST_DIR}"
                             LIBRARY_OUTPUT_DIRECTORY "${MANO_DIST_DIR}")

    foreach(configuration DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(
            ${target}
            PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${configuration}
                       "${MANO_DIST_DIR}"
                       LIBRARY_OUTPUT_DIRECTORY_${configuration}
                       "${MANO_DIST_DIR}")
    endforeach()
endfunction()
