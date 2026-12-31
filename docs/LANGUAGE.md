# Language

## Fonts

- No fonts ship with the game; it references fonts on the user's device, preferring Chinese-capable ones and falling back to others.
- Every glyph used in the UI must be a code point the device font actually covers — missing glyphs render as empty boxes. Prefer common blocks for symbols such as arrows (`▲`/`▼`) and avoid obscure ones.

## Localization

- The game supports Chinese and English. Every visible text, including status, hints and error messages, goes through localization; code never hardcodes a single language or holds visible text or a literal format string.
- Localized text lives in `assets/locales`, one JSON file per language named after its lowercase language code (`en.json`, `zh.json`); the file name is the language code. Localization IDs are `lowerCamelCase`; only IDs referenced by code or UI are allowed. The build rejects keys that do not match `^[a-z][A-Za-z0-9]*$`, duplicate keys, non-string values, empty strings and strings containing a NUL byte.
- Every language file must define its own `language`-prefixed label key for the language dropdown: `language` plus the capitalized camel-case language code, e.g. `languageEn` and `languageZh`; the build enforces their presence. All language files must define exactly the same key set in the same order as the first language file, and the configured default language must be one of the files.
- The build generates the ID constants and embeds all texts in one raw-DEFLATE arena inflated at startup, with the default language's file defining the key order and count.
- All visible text is looked up while a frame is drawn through `mano_locale_tr(locale, key, key_size)` with the catalog key passed as borrowed text (`const char *text, size_t size`). A template that embeds a value keeps a `printf` conversion in the locale file (`%s`, `%d`, `%u`, `%llu`, `%lld`, `%zu`, `%04x`, `%08x`, `%f`; literal `%` is `%%`) and is rendered by `mano_locale_format(locale, template_key, ...)`; the result is a `mano_text_result_t` whose `char *text` is allocated by the callee and freed by the caller, so a long nickname, path or number never truncates the line. Display templates that concatenate numbers and units also go through IDs.
- Log bodies are always localized and emitted in the game's current language. The inference module reports only a level, a stage code and numbers; the engine maps them to localized text, so the dll never assembles sentences.
- The interface language follows the system locale on first run — Chinese on a Chinese system, English everywhere else — then persists in the `language` field of `settings.json`; switching languages drops the cached text layouts and the next frame draws everything in the new language, with the window title updated as well. The new-game screen's default room name is the localized key `defaultRoomName` (`我的房间` / `My Room`).
- Language codes match exactly first, then fall back to the primary subtag ignoring the region suffix, so legacy `zh_cn` and `zh-CN` still resolve to `zh` and are normalized on the next save.
