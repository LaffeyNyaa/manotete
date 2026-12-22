#!/usr/bin/env bash

set -euo pipefail

binary="/opt/manotete/manotete"
data_home="${XDG_DATA_HOME:-${HOME:-/home/manotete}/.local/share}"
prefs="${data_home}/Manotete"

# Versions before 0.3.3 kept their data one level deeper because SDL appended
# the organisation name; flatten that legacy directory before the game runs,
# because the entrypoint rewrites the settings the game would otherwise find
# only after its own migration had moved the old files aside.
legacy="${data_home}/Manotete/Manotete"

if [ -d "$legacy" ]; then
    shopt -s dotglob nullglob

    for entry in "$legacy"/*; do
        name="${entry##*/}"

        if [ -e "$prefs/$name" ]; then
            mv "$entry" "$prefs/$name.migrated-backup"
        else
            mv "$entry" "$prefs/"
        fi
    done

    shopt -u dotglob nullglob

    rmdir "$legacy" 2> /dev/null || true
fi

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

resolved_key() {
    local explicit="${1:-}" provider="${2:-}"

    if [ -n "$explicit" ]; then
        printf '%s' "$explicit"
        return 0
    fi

    case "$provider" in
        '' | dashscope-cn-beijing) printf '%s' "${DASHSCOPE_API_KEY:-}" ;;
        tokenhub-cn-guangzhou) printf '%s' "${TOKENHUB_API_KEY:-}" ;;
        fish-audio) printf '%s' "${FISH_API_KEY:-}" ;;
        deepseek) printf '%s' "${DEEPSEEK_API_KEY:-}" ;;
        *) printf '' ;;
    esac
}

: "${MANOTETE_MAP:?MANOTETE_MAP must name the map the room serves}"

port="${MANOTETE_PORT:-13131}"
capacity="${MANOTETE_CAPACITY:-13}"

whole_number MANOTETE_PORT "$port"
whole_number MANOTETE_CAPACITY "$capacity"

if [ "$port" -lt 1 ] || [ "$port" -gt 65535 ]; then
    log "MANOTETE_PORT must be between 1 and 65535, got '${port}'"
    exit 1
fi

roles="${MANOTETE_ROLES:-[]}"

if ! printf '%s' "$roles" |
    jq -e 'type == "array" and all(.[];
        (type == "object")
        and ((.character_id | type) == "string")
        and (((.unique | type) == "null") or ((.unique | type) == "boolean"))
    )' > /dev/null 2>&1; then
    log 'MANOTETE_ROLES must be a JSON array of objects such as [{"character_id":"char1","unique":true}]'
    exit 1
fi

roles_count="$(printf '%s' "$roles" | jq 'length')"

if ! mkdir -p "$prefs" 2> /dev/null; then
    log "cannot write the user data directory ${prefs}; fix its owner on the host or set MANOTETE_UID/MANOTETE_GID"
    exit 1
fi

synthesis="$(as_bool "${MANOTETE_VOICE_SYNTHESIS:-false}")"
translation="$(as_bool "${MANOTETE_VOICE_TRANSLATION:-false}")"
host_roles="$(as_bool "${MANOTETE_HOST_ROLES:-false}")"
bots="$(as_bool "${MANOTETE_BOTS:-false}")"

tts_provider="${MANOTETE_ONLINE_TTS_PROVIDER:-dashscope-cn-beijing}"
tts_model="${MANOTETE_ONLINE_TTS_MODEL:-}"
tts_key="${MANOTETE_ONLINE_TTS_KEY:-}"
mt_provider="${MANOTETE_ONLINE_MT_PROVIDER:-dashscope-cn-beijing}"
mt_model="${MANOTETE_ONLINE_MT_MODEL:-}"
mt_key="${MANOTETE_ONLINE_MT_KEY:-}"
bots_provider="${MANOTETE_BOTS_PROVIDER:-dashscope-cn-beijing}"
bots_model="${MANOTETE_BOTS_MODEL:-}"
bots_key="${MANOTETE_BOTS_KEY:-}"

jq -n \
    --arg language "${MANOTETE_LANGUAGE:-en}" \
    --arg room_name "${MANOTETE_ROOM_NAME:-}" \
    --argjson capacity "$capacity" \
    --arg admin_password "${MANOTETE_ADMIN_PASSWORD:-}" \
    --argjson port "$port" \
    --argjson host_roles "$host_roles" \
    --argjson roles "$roles" \
    --argjson synthesis "$synthesis" \
    --argjson translation "$translation" \
    --argjson bots "$bots" \
    --arg tts_provider "$tts_provider" \
    --arg tts_model "$tts_model" \
    --arg tts_key "$tts_key" \
    --arg mt_provider "$mt_provider" \
    --arg mt_model "$mt_model" \
    --arg mt_key "$mt_key" \
    --arg bots_provider "$bots_provider" \
    --arg bots_model "$bots_model" \
    --arg bots_key "$bots_key" \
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
        online_mt: $translation,
        online_tts_provider: $tts_provider,
        online_tts_model: $tts_model,
        online_tts_key: $tts_key,
        online_mt_provider: $mt_provider,
        online_mt_model: $mt_model,
        online_mt_key: $mt_key,
        bots: $bots,
        bots_provider: $bots_provider,
        bots_model: $bots_model,
        bots_key: $bots_key
    }' > "$prefs/settings.json"

if [ "$translation" = true ] && [ "$synthesis" = false ]; then
    log 'MANOTETE_VOICE_TRANSLATION needs MANOTETE_VOICE_SYNTHESIS; the room will not translate'
fi

if [ "$synthesis" = true ] && [ -z "$(resolved_key "$tts_key" "$tts_provider")" ]; then
    log 'speech synthesis is on but no online key is set; the room will not synthesize'
fi

if [ "$synthesis" = true ] && [ "$translation" = true ] &&
    [ -z "$(resolved_key "$mt_key" "$mt_provider")" ]; then
    log 'auto translation is on but no online key is set; the room will not translate'
fi

if [ "$host_roles" = true ] && [ "$roles_count" = 0 ]; then
    log 'MANOTETE_HOST_ROLES is on but MANOTETE_ROLES is empty; the room will list no characters'
fi

if [ "$bots" = true ] && [ -z "$(resolved_key "$bots_key" "$bots_provider")" ]; then
    log 'computer players are on but no online key is set; the room cannot run them'
fi

if [ "$bots" = true ] && [ -z "${MANOTETE_ADMIN_PASSWORD:-}" ]; then
    log 'computer players are on but MANOTETE_ADMIN_PASSWORD is empty; nobody can log in as admin to add them'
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

    backup="${prefs}/.manotete-previous-${category}-${name}"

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

import_packages /maps .manotetemap map maps
import_packages /characters .manotetecharacter character characters

exec "$binary" --map "$MANOTETE_MAP"
