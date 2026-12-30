# Shared helpers for the script-mode embedders under cmake/Embed*.cmake.

# Derive the include guard macro from a generated header's path. Everything
# under <build>/generated/ keeps its path, except a leading manotete/ that the
# MANO_ prefix already stands for.
function(mano_embed_guard output_header out_var)
    string(REPLACE "\\" "/" header_path "${output_header}")

    if(header_path MATCHES ".*/generated/(.*)$")
        set(include_path "${CMAKE_MATCH_1}")
    else()
        get_filename_component(include_path "${header_path}" NAME)
    endif()

    if(include_path MATCHES "^manotete/(.*)$")
        set(include_path "${CMAKE_MATCH_1}")
    endif()

    string(TOUPPER "${include_path}" guard)
    string(REGEX REPLACE "[^A-Z0-9]" "_" guard "${guard}")

    if(NOT guard MATCHES "^MANO_")
        set(guard "MANO_${guard}")
    endif()

    set(${out_var}
        "${guard}"
        PARENT_SCOPE)
endfunction()

# Format a hex string as a 16-byte-per-row C initializer body.
function(mano_embed_format_hex_bytes source_hex out_var)
    string(LENGTH "${source_hex}" hex_length)
    math(EXPR byte_count "${hex_length} / 2")

    set(bytes "    ")
    math(EXPR last_byte_index "${byte_count} - 1")

    foreach(byte_index RANGE 0 ${last_byte_index})
        math(EXPR char_index "${byte_index} * 2")
        string(SUBSTRING "${source_hex}" "${char_index}" 2 byte)
        string(APPEND bytes "0x${byte}")

        if(byte_index LESS last_byte_index)
            math(EXPR column "${byte_index} % 16")

            if(column EQUAL 15)
                string(APPEND bytes ",\n    ")
            else()
                string(APPEND bytes ", ")
            endif()
        endif()
    endforeach()

    set(${out_var}
        "${bytes}"
        PARENT_SCOPE)
endfunction()

# Format a binary file as a 16-byte-per-row C initializer body.
function(mano_embed_hex_bytes source_file out_var)
    file(READ "${source_file}" source_hex HEX)
    mano_embed_format_hex_bytes("${source_hex}" bytes)

    set(${out_var}
        "${bytes}"
        PARENT_SCOPE)
endfunction()

# Format a text file as a NUL-terminated C byte initializer body. A byte array
# avoids a single string literal longer than the ISO C minimum translation
# limit, which shaders routinely exceed.
function(mano_embed_text_bytes source_file out_var)
    file(READ "${source_file}" source_text)
    string(REPLACE "\r\n" "\n" source_text "${source_text}")
    string(HEX "${source_text}" source_hex)
    string(APPEND source_hex "00")
    mano_embed_format_hex_bytes("${source_hex}" bytes)

    set(${out_var}
        "${bytes}"
        PARENT_SCOPE)
endfunction()

# CONFIGURE rather than WRITE: WRITE emits CRLF on Windows, and CONFIGURE skips
# rewriting when the content is unchanged.
function(mano_embed_write output_path content)
    get_filename_component(output_directory "${output_path}" DIRECTORY)

    if(output_directory)
        file(MAKE_DIRECTORY "${output_directory}")
    endif()

    file(
        CONFIGURE
        OUTPUT
        "${output_path}"
        CONTENT
        "${content}"
        NEWLINE_STYLE
        UNIX)
endfunction()
