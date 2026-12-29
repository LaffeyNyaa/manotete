import json
import pathlib
import re
import sys
import zlib

LINE_BYTES = 16

CAMEL_KEY = re.compile(r"^[a-z][A-Za-z0-9]*$")


class EmbedError(Exception):
    pass


def fail(message: str) -> None:
    raise EmbedError(message)


def unique_pairs(pairs):
    keys = [key for key, _ in pairs]

    if len(keys) != len(set(keys)):
        fail("duplicate keys in JSON object")

    return dict(pairs)


def camel_case(value: str) -> str:
    tokens = [token for token in value.lower().replace("-", "_").split("_") if token]
    head, *rest = tokens

    return head + "".join(token[:1].upper() + token[1:] for token in rest)


def selector_label_key(code: str) -> str:
    camel = camel_case(code)

    return "language" + camel[:1].upper() + camel[1:]


def c_string(value: str) -> str:
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def byte_array(value: bytes) -> str:
    rows = []

    for start in range(0, len(value), LINE_BYTES):
        row = value[start : start + LINE_BYTES]
        joined = ", ".join(f"0x{byte:02x}" for byte in row)

        rows.append(f"    {joined},")

    return "\n".join(rows)


def load_language(path: pathlib.Path) -> dict:
    try:
        document = json.loads(
            path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique_pairs
        )
    except json.JSONDecodeError as error:
        fail(f"{path.name} is not valid JSON ({error})")

    if not isinstance(document, dict):
        fail(f"{path.name} must contain a JSON object")

    if len(document) < 1:
        fail(f"{path.name} has no text entries")

    for key, value in document.items():
        if CAMEL_KEY.match(key) is None:
            fail(f'{path.name} has non-camelCase key "{key}"')

        if not isinstance(value, str):
            fail(f'{path.name} key "{key}" is not a string')

        if value == "":
            fail(f'{path.name} key "{key}" is empty')

        if "\x00" in value:
            fail(f'{path.name} key "{key}" holds a NUL byte')

    return document


def build_blob(languages, keys):
    parts = []
    offsets = []
    cursor = 0

    for document in languages:
        offsets.append(cursor)

        for key in keys:
            payload = document[key].encode("utf-8")
            parts.append(payload + b"\x00")
            cursor += len(payload) + 1

    return b"".join(parts), offsets


def compress(raw: bytes) -> bytes:
    compressor = zlib.compressobj(9, zlib.DEFLATED, -15)
    blob = compressor.compress(raw) + compressor.flush()
    restored = zlib.decompressobj(-15).decompress(blob)

    if restored != raw:
        fail("deflate round-trip check failed")

    return blob


def key_symbol(prefix: str, key: str) -> str:
    return f"{prefix}_key_{key}"


def build_header(prefix: str, keys, default_language: str) -> str:
    constants = "\n".join(
        f"extern const char {key_symbol(prefix, key)}[];" for key in keys
    )

    return (
        "#ifndef MANO_LOCALES_EMBEDDED_H\n"
        "#define MANO_LOCALES_EMBEDDED_H\n"
        "\n"
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "\n"
        "/// One language block of the embedded locale table: its NUL-terminated\n"
        "/// code, the NUL-terminated catalog key of its selector label and the\n"
        "/// byte offset of its texts inside the inflated blob.\n"
        "typedef struct mano_i18n_embedded_language_entry {\n"
        "    const char *code;\n"
        "    const char *name_key;\n"
        "    uint32_t texts_offset;\n"
        "} mano_i18n_embedded_language_entry_t;\n"
        "\n"
        "// The embedded locale data: every language's texts as one raw DEFLATE\n"
        f"// blob. {default_language} is the default language; its file defines\n"
        "// the key order and count. Each language block holds the texts of\n"
        "// the keys in that order, each terminated by one NUL byte.\n"
        "\n"
        f"{constants}\n"
        "\n"
        f"extern const size_t {prefix}_key_count;\n"
        f"extern const char *const {prefix}_keys[];\n"
        f"extern const size_t {prefix}_language_count;\n"
        f"extern const char {prefix}_default_language[];\n"
        f"extern const unsigned char {prefix}_blob[];\n"
        f"extern const uint32_t {prefix}_blob_size;\n"
        f"extern const uint32_t {prefix}_blob_raw_size;\n"
        f"extern const mano_i18n_embedded_language_entry_t {prefix}_languages[];\n"
        "\n"
        "#endif // MANO_LOCALES_EMBEDDED_H\n"
    )


def build_source(prefix: str, keys, entries, default_language, blob, raw_size):
    key_definitions = "\n".join(
        f"const char {key_symbol(prefix, key)}[] = {c_string(key)};" for key in keys
    )

    key_rows = "\n".join(f"    {key_symbol(prefix, key)}," for key in keys)

    language_rows = "\n".join(
        f"    {{ {c_string(code)}, {c_string(name_key)}, {offset}u }},"
        for code, name_key, offset in entries
    )

    bytes_text = byte_array(blob) if blob else "    0x00,"

    return (
        '#include "locales_embedded.h"\n'
        "\n"
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "\n"
        f"{key_definitions}\n"
        "\n"
        f"const size_t {prefix}_key_count = {len(keys)};\n"
        "\n"
        f"const char *const {prefix}_keys[] = {{\n"
        f"{key_rows}\n"
        "};\n"
        "\n"
        f"const char {prefix}_default_language[] = {c_string(default_language)};\n"
        "\n"
        f"const unsigned char {prefix}_blob[] = {{\n"
        f"{bytes_text}\n"
        "};\n"
        "\n"
        f"const uint32_t {prefix}_blob_size = (uint32_t)sizeof({prefix}_blob);\n"
        f"const uint32_t {prefix}_blob_raw_size = {raw_size}u;\n"
        "\n"
        f"const mano_i18n_embedded_language_entry_t {prefix}_languages[] = {{\n"
        f"{language_rows}\n"
        "};\n"
        "\n"
        f"const size_t {prefix}_language_count =\n"
        f"    sizeof({prefix}_languages) / sizeof({prefix}_languages[0]);\n"
    )


def write_if_changed(path: pathlib.Path, content: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    payload = content.encode("utf-8")

    if not path.is_file() or path.read_bytes() != payload:
        path.write_bytes(payload)


def main(argv: list[str]) -> int:
    if len(argv) < 6:
        sys.stderr.write(
            "usage: embed_locales.py <output.h> <output.c> <prefix> "
            "<default-code> <source>...\n"
        )

        return 1

    prefix = argv[3]
    default_language = argv[4]
    sources = [pathlib.Path(argument) for argument in argv[5:]]
    loaded = []
    common_keys = None

    for source in sources:
        code = source.stem
        document = load_language(source)
        keys = list(document)

        selector = selector_label_key(code)

        if selector not in document:
            fail(
                f'locales: {source.name} is missing the selector label key "{selector}"'
            )

        if common_keys is None:
            common_keys = keys
        elif keys != common_keys:
            fail(
                f"locales: {source.name} does not define the same keys as "
                "the first language file"
            )

        loaded.append((code, document))

    if all(code != default_language for code, _ in loaded):
        fail(
            f'locales: default language "{default_language}" is not one of '
            "the language files"
        )

    ordered = [default_language] + [
        code for code, _ in loaded if code != default_language
    ]

    by_code = dict(loaded)
    languages = [by_code[code] for code in ordered]
    raw, offsets = build_blob(languages, common_keys)
    blob = compress(raw)

    entries = [
        (code, selector_label_key(code), offset)
        for code, offset in zip(ordered, offsets)
    ]

    write_if_changed(
        pathlib.Path(argv[1]),
        build_header(prefix, common_keys, default_language),
    )

    write_if_changed(
        pathlib.Path(argv[2]),
        build_source(prefix, common_keys, entries, default_language, blob, len(raw)),
    )

    sys.stdout.write(
        f"embedded {len(ordered)} languages x {len(common_keys)} keys: "
        f"{len(raw)} -> {len(blob)} bytes\n"
    )

    return 0


if __name__ == "__main__":
    try:
        sys.exit(main(sys.argv))
    except EmbedError as error:
        sys.stderr.write(f"locales error: {error}\n")
        sys.exit(1)
