# Locates a Python interpreter that can run the embed scripts. Probing with
# `import zlib` rejects interpreters that ship without it and the Windows Store
# alias, so the build fails at configure-time discovery rather than mid-compile
# with a confusing exit code.
function(manotete_find_embed_python out_var)
    set(found "")

    foreach(candidate python3 python)
        find_program(candidate_path "${candidate}")

        if(candidate_path)
            execute_process(
                COMMAND "${candidate_path}" -c "import zlib"
                RESULT_VARIABLE probe_result
                OUTPUT_QUIET ERROR_QUIET)

            if(probe_result EQUAL 0)
                set(found "${candidate_path}")
                break()
            endif()
        endif()
    endforeach()

    if(NOT found)
        message(
            FATAL_ERROR
                "no Python interpreter with zlib found; install Python 3 and keep it on PATH"
        )
    endif()

    set(${out_var}
        "${found}"
        PARENT_SCOPE)
endfunction()
