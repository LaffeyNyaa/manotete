if(CMAKE_ARGC LESS 8)
    message(
        FATAL_ERROR
            "usage: cmake -P cmake/EmbedLocales.cmake <output.h> <output.cpp> <namespace> <default-code> <source>..."
    )
endif()

# `en` becomes `en`, `zh_hk` becomes `zhHk`.
function(camel_case value out_var)
    string(REPLACE "-" "_" flattened "${value}")
    string(TOLOWER "${flattened}" flattened)
    string(REPLACE "_" ";" tokens "${flattened}")
    set(result "")

    foreach(token ${tokens})
        string(LENGTH "${token}" token_length)

        if(token_length GREATER 0)
            if("${result}" STREQUAL "")
                string(APPEND result "${token}")
            else()
                string(SUBSTRING "${token}" 0 1 head)
                string(SUBSTRING "${token}" 1 -1 tail)
                string(TOUPPER "${head}" head)
                string(APPEND result "${head}${tail}")
            endif()
        endif()
    endforeach()

    set(${out_var}
        "${result}"
        PARENT_SCOPE)
endfunction()

# The selector label key a language file must define: `en` gives `languageEn`.
function(selector_label_key code out_var)
    camel_case("${code}" camel_code)
    string(SUBSTRING "${camel_code}" 0 1 head)
    string(SUBSTRING "${camel_code}" 1 -1 tail)
    string(TOUPPER "${head}" head)

    set(${out_var}
        "language${head}${tail}"
        PARENT_SCOPE)
endfunction()

set(output_header "${CMAKE_ARGV3}")
set(output_source "${CMAKE_ARGV4}")
set(output_namespace "${CMAKE_ARGV5}")
set(default_language "${CMAKE_ARGV6}")
math(EXPR last_argument_index "${CMAKE_ARGC} - 1")

set(language_codes "")
set(language_symbols "")
set(common_keys "")

foreach(argument_index RANGE 7 ${last_argument_index})
    set(source_file "${CMAKE_ARGV${argument_index}}")
    get_filename_component(language_code "${source_file}" NAME_WE)
    string(REPLACE "." "_" language_symbol "${language_code}")
    string(REPLACE "-" "_" language_symbol "${language_symbol}")

    file(READ "${source_file}" source_json)
    string(REPLACE "\r\n" "\n" source_json "${source_json}")

    string(JSON document_type ERROR_VARIABLE parse_error TYPE "${source_json}")

    if(parse_error)
        message(
            FATAL_ERROR
                "locales: ${source_file} is not valid JSON (${parse_error})")
    endif()
    if(NOT document_type STREQUAL "OBJECT")
        message(
            FATAL_ERROR "locales: ${source_file} must contain a JSON object")
    endif()
    string(JSON key_count LENGTH "${source_json}")

    if(key_count LESS 1)
        message(FATAL_ERROR "locales: ${source_file} has no text entries")
    endif()
    set(file_keys "")
    set(entries "")
    set(entry_separator "")
    math(EXPR last_key_index "${key_count} - 1")

    foreach(key_index RANGE 0 ${last_key_index})
        string(JSON key MEMBER "${source_json}" ${key_index})

        if(NOT key MATCHES "^[a-z][A-Za-z0-9]*$")
            message(
                FATAL_ERROR
                    "locales: ${source_file} has non-camelCase key \"${key}\"")
        endif()
        string(JSON value_type TYPE "${source_json}" "${key}")

        if(NOT value_type STREQUAL "STRING")
            message(
                FATAL_ERROR
                    "locales: ${source_file} key \"${key}\" is not a string")
        endif()
        string(JSON value GET "${source_json}" "${key}")

        if(value STREQUAL "")
            message(
                FATAL_ERROR "locales: ${source_file} key \"${key}\" is empty")
        endif()
        string(REPLACE "\\" "\\\\" value "${value}")
        string(REPLACE "\"" "\\\"" value "${value}")
        string(REPLACE "\n" "\\n" value "${value}")
        string(REPLACE "\r" "\\r" value "${value}")
        string(REPLACE "\t" "\\t" value "${value}")

        string(APPEND entries "${entry_separator}    \"${value}\"")
        set(entry_separator ",\n")
        list(APPEND file_keys "${key}")
    endforeach()
    if(common_keys STREQUAL "")
        set(common_keys "${file_keys}")
    elseif(NOT common_keys STREQUAL file_keys)
        message(
            FATAL_ERROR
                "locales: ${source_file} does not define the same keys as the first language file"
        )
    endif()
    selector_label_key("${language_code}" selector_label_key)
    list(FIND file_keys "${selector_label_key}" selector_label_index)

    if(selector_label_index LESS 0)
        message(
            FATAL_ERROR
                "locales: ${source_file} is missing the selector label key \"${selector_label_key}\""
        )
    endif()
    set(${language_symbol}_texts "${entries}")

    list(APPEND language_codes "${language_code}")
    list(APPEND language_symbols "${language_symbol}")
endforeach()

list(FIND language_codes "${default_language}" default_index)

if(default_index LESS 0)
    message(
        FATAL_ERROR
            "locales: default language \"${default_language}\" is not one of the language files"
    )
endif()

list(LENGTH language_codes language_count)
list(LENGTH common_keys key_count)
math(EXPR last_language_index "${language_count} - 1")

# The default language leads, so that selectors list it first.
set(ordered_indexes "${default_index}")

foreach(language_index RANGE 0 ${last_language_index})
    if(NOT language_index EQUAL default_index)
        list(APPEND ordered_indexes "${language_index}")
    endif()
endforeach()

set(content
    "#ifndef LOCALES_EMBEDDED_H\n#define LOCALES_EMBEDDED_H\n\n#include <cstddef>\n#include <string_view>\n\n"
)

string(APPEND content "namespace ${output_namespace} {\n\nnamespace key {\n")

get_filename_component(header_name "${output_header}" NAME)

set(definitions
    "#include \"${header_name}\"\n\n#include <cstddef>\n#include <string_view>\n\nnamespace ${output_namespace} {\n\nnamespace key {\n"
)

foreach(text_key ${common_keys})
    string(APPEND content
           "inline constexpr std::string_view ${text_key} = \"${text_key}\";\n")
endforeach()

string(APPEND content "}\n\nnamespace embedded {\n\n")
string(APPEND definitions "}\n\nnamespace embedded {\n\n")

string(APPEND content "extern const std::size_t key_count;\n\n")
string(APPEND definitions "const std::size_t key_count = ${key_count};\n\n")

string(APPEND content "extern const std::string_view keys[];\n\n")
string(APPEND definitions "const std::string_view keys[] = {\n")

foreach(text_key ${common_keys})
    string(APPEND definitions "    key::${text_key},\n")
endforeach()

string(APPEND definitions "};\n\n")

string(APPEND content "extern const std::size_t language_count;\n\n")

string(APPEND definitions
       "const std::size_t language_count = ${language_count};\n\n")

string(APPEND content "extern const std::string_view default_language;\n\n")

string(APPEND definitions
       "const std::string_view default_language = \"${default_language}\";\n\n")

string(
    APPEND
    content
    "struct language_entry {\n    std::string_view code;\n    std::string_view name_key;\n    const std::string_view *texts;\n};\n\n"
)

foreach(language_index ${ordered_indexes})
    list(GET language_symbols ${language_index} language_symbol)

    string(APPEND content
           "extern const std::string_view ${language_symbol}_texts[];\n")

    string(APPEND definitions
           "const std::string_view ${language_symbol}_texts[] = {\n")

    string(APPEND definitions "${${language_symbol}_texts},\n};\n\n")
endforeach()

string(APPEND content "extern const language_entry languages[];\n")
string(APPEND definitions "const language_entry languages[] = {\n")

foreach(language_index ${ordered_indexes})
    list(GET language_codes ${language_index} language_code)
    list(GET language_symbols ${language_index} language_symbol)
    selector_label_key("${language_code}" selector_label_key)

    string(
        APPEND
        definitions
        "    {\"${language_code}\", \"${selector_label_key}\", ${language_symbol}_texts},\n"
    )
endforeach()

string(APPEND content
       "\n} // namespace embedded\n\n}\n\n#endif // LOCALES_EMBEDDED_H\n")

string(APPEND definitions "};\n\n} // namespace embedded\n\n}\n")

get_filename_component(output_directory "${output_header}" DIRECTORY)

if(output_directory)
    file(MAKE_DIRECTORY "${output_directory}")
endif()

get_filename_component(source_directory "${output_source}" DIRECTORY)

if(source_directory)
    file(MAKE_DIRECTORY "${source_directory}")
endif()

# CONFIGURE, not WRITE: file(WRITE) emits CRLF on Windows, and CONFIGURE skips
# rewriting when the content is unchanged.
file(
    CONFIGURE
    OUTPUT
    "${output_header}"
    CONTENT
    "${content}"
    NEWLINE_STYLE
    UNIX)

file(
    CONFIGURE
    OUTPUT
    "${output_source}"
    CONTENT
    "${definitions}"
    NEWLINE_STYLE
    UNIX)
