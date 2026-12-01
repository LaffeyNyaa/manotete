#!/usr/bin/env bash

set -euo pipefail

binary="/opt/manotete/manotete"
data_home="${XDG_DATA_HOME:-${HOME:-/home/mano}/.local/share}"
prefs="${data_home}/Manotete/Manotete"
state="${prefs}/.docker-imports.json"

log() {
    printf '[entrypoint] %s\n' "$*" >&2
}

as_bool() {
    case "$(printf '%s' "${1:-}" | tr '[:upper:]' '[:lower:]')" in
        1 | true | yes | on) printf 'true' ;;
        *) printf 'false' ;;
    esac
}

whole_number() {
    case "${2:-}" in
        '' | *[!0-9]*)
            log "$1 must be a whole number, got '${2:-}'"
            exit 1
            ;;
    esac
}

: "${MANO_MAP:?MANO_MAP must name the map the room serves}"

port="${MANO_PORT:-13131}"
capacity="${MANO_CAPACITY:-13}"

whole_number MANO_PORT "$port"
whole_number MANO_CAPACITY "$capacity"

roles="${MANO_ROLES:-[]}"

if ! printf '%s' "$roles" |
    jq -e 'type == "array" and all(.[]; type == "object" and (.character_id | type == "string"))' > /dev/null 2>&1; then
    log 'MANO_ROLES must be a JSON array of objects such as [{"character_id":"char1","unique":true}]'
    exit 1
fi

if ! mkdir -p "$prefs" 2> /dev/null; then
    log "cannot write the user data directory ${prefs}; fix its owner on the host or set MANO_UID/MANO_GID"
    exit 1
fi

synthesis="$(as_bool "${MANO_VOICE_SYNTHESIS:-false}")"
translation="$(as_bool "${MANO_VOICE_TRANSLATION:-false}")"
host_roles="$(as_bool "${MANO_HOST_ROLES:-false}")"

jq -n \
    --arg language "${MANO_LANGUAGE:-en}" \
    --arg room_name "${MANO_ROOM_NAME:-}" \
    --argjson capacity "$capacity" \
    --arg admin_password "${MANO_ADMIN_PASSWORD:-}" \
    --argjson port "$port" \
    --argjson host_roles "$host_roles" \
    --argjson roles "$roles" \
    --argjson synthesis "$synthesis" \
    --argjson translation "$translation" \
    --arg tts_provider "${MANO_ONLINE_TTS_PROVIDER:-}" \
    --arg tts_model "${MANO_ONLINE_TTS_MODEL:-}" \
    --arg tts_key "${MANO_ONLINE_TTS_KEY:-}" \
    --arg mt_provider "${MANO_ONLINE_MT_PROVIDER:-}" \
    --arg mt_model "${MANO_ONLINE_MT_MODEL:-}" \
    --arg mt_key "${MANO_ONLINE_MT_KEY:-}" \
    '{
        language: $language,
        lobby_room_name: $room_name,
        lobby_capacity: $capacity,
        lobby_admin_password: $admin_password,
        lobby_port: $port,
        lobby_host_roles: $host_roles,
        lobby_roles: $roles,
        voice_synthesis: $synthesis,
        voice_translation: $translation,
        online_tts: $synthesis,
        online_mt: $translation,
        online_tts_provider: $tts_provider,
        online_tts_model: $tts_model,
        online_tts_key: $tts_key,
        online_mt_provider: $mt_provider,
        online_mt_model: $mt_model,
        online_mt_key: $mt_key
    }' > "$prefs/settings.json"

if [ "$translation" = true ] && [ "$synthesis" = false ]; then
    log 'MANO_VOICE_TRANSLATION needs MANO_VOICE_SYNTHESIS; the room will not translate'
fi

if [ "$synthesis" = true ] && [ -z "${MANO_ONLINE_TTS_KEY:-}" ] && [ -z "${DASHSCOPE_API_KEY:-}" ]; then
    log 'speech synthesis is on but no online key is set; the room will not synthesize'
fi

if [ "$host_roles" = true ] && [ "$roles" = '[]' ]; then
    log 'MANO_HOST_ROLES is on but MANO_ROLES is empty; the room will list no characters'
fi

[ -f "$state" ] || printf '{"maps":{},"characters":{}}\n' > "$state"

import_package() {
    local file="$1" kind="$2" category="$3"
    local manifest id name package_kind digest recorded target backup

    if ! manifest="$(unzip -p "$file" manifest.json 2> /dev/null)"; then
        log "refusing ${file}: not a readable Manotete package"
        exit 1
    fi

    id="$(printf '%s' "$manifest" | jq -r '.id // empty' 2> /dev/null || true)"
    name="$(printf '%s' "$manifest" | jq -r '(.name // "") | gsub("^\\s+|\\s+$"; "")' 2> /dev/null || true)"
    package_kind="$(printf '%s' "$manifest" | jq -r '.kind // empty' 2> /dev/null || true)"

    case "$name" in
        '' | . | .. | */*)
            log "refusing ${file}: package name '${name}' is missing or not a plain folder name"
            exit 1
            ;;
    esac

    if [ "$package_kind" != "$kind" ]; then
        log "refusing ${file}: expected a ${kind} package, found '${package_kind}'"
        exit 1
    fi

    digest="$(sha256sum "$file" | cut -d ' ' -f 1)"

    recorded="$(jq -r --arg category "$category" --arg name "$name" --arg id "$id" \
        '.[$category][$name] // (if $id == "" then null else .[$category][$id] end) // empty' \
        "$state" 2> /dev/null || true)"

    target="${prefs}/${category}/${name}"

    if [ -d "$target" ] && [ "$recorded" = "$digest" ]; then
        log "keeping ${category}/${name} from the data volume"
        return 0
    fi

    backup="${prefs}/.mano-previous-${category}-${name}"

    rm -rf "$backup"

    if [ -d "$target" ]; then
        mv "$target" "$backup"
    fi

    if ! "$binary" --import "$file"; then
        rm -rf "$target"

        if [ -d "$backup" ]; then
            mv "$backup" "$target"
        fi

        log "failed to import ${file}"
        exit 1
    fi

    rm -rf "$backup"

    jq --arg category "$category" --arg name "$name" --arg digest "$digest" \
        '.[$category] = ((.[$category] // {}) + {($name): $digest})' \
        "$state" > "${state}.tmp"

    mv "${state}.tmp" "$state"
    log "imported ${category}/${name}"
}

import_packages() {
    local directory="$1" extension="$2" kind="$3" category="$4"
    local file

    [ -d "$directory" ] || return 0

    while IFS= read -r -d '' file; do
        import_package "$file" "$kind" "$category"
    done < <(find "$directory" -maxdepth 1 -type f -name "*${extension}" -print0 | sort -z)
}

import_packages /maps .manomap map maps
import_packages /characters .manocharacter character characters

exec "$binary" --map "$MANO_MAP"
