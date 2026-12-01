# Language

- No fonts ship with the game; it references fonts on the user's device, preferring Chinese-capable ones and falling back to others.
- Every glyph used in the UI must be a code point the device font actually covers — missing glyphs render as empty boxes. Prefer common blocks for symbols such as arrows (`▲`/`▼`) and avoid obscure ones.
- Localized text lives in `assets/locales`, one JSON per language named after its lowercase language code (`en.json`, `zh.json`); the file name is the language code. IDs are `lowerCamelCase`. The build generates ID constants and text tables, and only IDs referenced by code or UI are allowed.
- UI text uses `{id}` placeholders in `assets/locales` and is looked up while a frame is drawn through `i18n::tr(i18n::key::id)`. Display templates that concatenate numbers and units also go through IDs, so no visible text or literal format strings appear in code.
- The interface language follows the system locale on first run — Chinese on a Chinese system, English everywhere else — then persists in the `language` field of `settings.json`; switching languages drops the cached text layouts and the next frame draws everything in the new language, with the window title updated as well.
- Language codes match exactly first, then fall back to the primary subtag ignoring the region suffix, so legacy `zh_cn` and `zh-CN` still resolve to `zh` and are normalized on the next save.
