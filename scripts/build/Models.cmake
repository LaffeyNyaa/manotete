# Model download for --inference: fetch GGUF models missing from the gitignored
# assets/models directory.

set(MANO_MODEL_NAMES "Hy-MT2-1.8B-Q4_K_M.gguf")

set(MANO_MODEL_URL_BASE
    "https://huggingface.co/LaffeyNyaa/manotete/resolve/main")

# Known-good digests: a mirror or CDN that serves altered bytes must fail the
# build instead of silently shipping a poisoned model. Bump a digest only after
# verifying the replacement against the upstream publication.
set(MANO_MODEL_SHA256_HY
    "dc5f44fcf1fa496ee7ad725982c0c8c553a4de00259b53af84c4b89fb0c06699")

function(mano_models_ensure root)
    set(directory "${root}/assets/models")
    set(missing "")

    foreach(name IN LISTS MANO_MODEL_NAMES)
        if(NOT EXISTS "${directory}/${name}")
            list(APPEND missing "${name}")
        endif()
    endforeach()

    list(LENGTH MANO_MODEL_NAMES model_count)

    if(NOT missing)
        message(
            STATUS
                "models: ${model_count} files already present in ${directory}")

        return()
    endif()

    file(MAKE_DIRECTORY "${directory}")

    foreach(name IN LISTS missing)
        set(path "${directory}/${name}")
        set(url "${MANO_MODEL_URL_BASE}/${name}?download=true")

        if(name STREQUAL "Hy-MT2-1.8B-Q4_K_M.gguf")
            set(expected_hash "${MANO_MODEL_SHA256_HY}")
        else()
            mano_options_error(
                "error: no pinned sha256 for ${name}; add it to models.cmake.")
        endif()
        file(
            DOWNLOAD "${url}" "${path}"
            STATUS download_status
            EXPECTED_HASH SHA256=${expected_hash})

        list(GET download_status 0 code)
        list(GET download_status 1 message)

        if(NOT code EQUAL 0)
            file(REMOVE "${path}")

            mano_options_error(
                "error: failed to download ${name} from HuggingFace.\n       When the network needs a proxy, set HTTP_PROXY/HTTPS_PROXY.\n       (${message})"
            )
        endif()
        if(NOT EXISTS "${path}")
            mano_options_error(
                "error: download of ${name} produced no file at ${path}.")
        endif()
        message(STATUS "models: downloaded ${name} into ${directory}")
    endforeach()
endfunction()
