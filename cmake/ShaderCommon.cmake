include_guard()

# Host-scoped build tools live under the host triplet directory, whose name the
# toolchain does not expose; match any triplet directory instead.
if(DEFINED VCPKG_INSTALLED_DIR)
    set(MANO_SHADER_TOOLS_ROOT "${VCPKG_INSTALLED_DIR}")
else()
    set(MANO_SHADER_TOOLS_ROOT "${CMAKE_BINARY_DIR}/vcpkg_installed")
endif()

function(mano_find_shader_tool directory executable out_var)
    file(GLOB candidates
         "${MANO_SHADER_TOOLS_ROOT}/*/tools/${directory}/${executable}*")

    foreach(candidate IN LISTS candidates)
        if(EXISTS "${candidate}")
            set(${out_var}
                "${candidate}"
                PARENT_SCOPE)

            return()
        endif()
    endforeach()

    find_program(${out_var} NAMES "${executable}")

    if(NOT ${out_var})
        message(
            FATAL_ERROR
                "${executable} was not found; install the vcpkg ${directory} port"
        )
    endif()

    set(${out_var}
        "${${out_var}}"
        PARENT_SCOPE)
endfunction()

# Compile one shader source into the form MANO_SHADER_EMBED_MODE needs and store
# the final artifact path in out_var.
function(mano_add_shader_command source generated_dir suffix profile out_var)
    get_filename_component(name "${source}" NAME)
    get_filename_component(stem "${source}" NAME_WE)

    set(spv "${generated_dir}/${stem}${suffix}.spv")

    if(MANO_SHADER_EMBED_MODE STREQUAL "binary")
        set(hlsl "${generated_dir}/${stem}${suffix}.hlsl")
        set(final "${generated_dir}/${stem}${suffix}.cso")

        add_custom_command(
            OUTPUT "${final}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${generated_dir}"
            COMMAND "${MANO_GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 -o
                    "${spv}" "${source}"
            COMMAND "${MANO_SPIRV_CROSS}" --hlsl --shader-model 50 "${spv}"
                    --output "${hlsl}"
            COMMAND "${MANO_FXC}" /nologo /T ${profile} /E main /O3 /Fo
                    "${final}" "${hlsl}"
            BYPRODUCTS "${spv}" "${hlsl}"
            DEPENDS "${source}"
            COMMENT "Generating ${name} (DXBC)"
            VERBATIM)
    else()
        set(final "${generated_dir}/${name}")

        add_custom_command(
            OUTPUT "${final}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${generated_dir}"
            COMMAND "${MANO_GLSLANG_VALIDATOR}" -V --target-env vulkan1.0 -o
                    "${spv}" "${source}"
            COMMAND "${MANO_SPIRV_CROSS}" ${MANO_SPIRV_CROSS_FLAGS} "${spv}"
                    --output "${final}"
            BYPRODUCTS "${spv}"
            DEPENDS "${source}"
            COMMENT "Generating ${name} (${MANO_SPIRV_CROSS_FLAGS})"
            VERBATIM)
    endif()

    set(${out_var}
        "${final}"
        PARENT_SCOPE)
endfunction()
