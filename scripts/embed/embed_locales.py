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


def build_header(namespace: str, keys, default_language: str) -> str:
    constants = "\n".join(
        f"inline constexpr std::string_view {key} = {c_string(key)};" for key in keys
    )

    return (
        "#ifndef LOCALES_EMBEDDED_H\n"
        "#define LOCALES_EMBEDDED_H\n"
        "\n"
        "#include <cstddef>\n"
        "#include <cstdint>\n"
        "#include <string_view>\n"
        "\n"
        f"namespace {namespace} {{\n"
        "\n"
        "namespace key {\n"
        f"{constants}\n"
        "} // namespace key\n"
        "\n"
        "/**\n"
        " * The embedded locale data: every language's texts as one raw DEFLATE\n"
        f" * blob. `{default_language}` is the default language; its file defines\n"
        " * the key order and count. Each language block holds the texts of\n"
        " * `keys` in that order, each terminated by one NUL byte.\n"
        " */\n"
        "namespace embedded {\n"
        "\n"
        "struct language_entry {\n"
        "    std::string_view code;\n"
        "    std::string_view name_key;\n"
        "    std::uint32_t texts_offset;\n"
        "};\n"
        "\n"
        "extern const std::size_t key_count;\n"
        "extern const std::string_view *const keys[];\n"
        "extern const std::size_t language_count;\n"
        "extern const std::string_view default_language;\n"
        "extern const unsigned char blob[];\n"
        "extern const std::uint32_t blob_size;\n"
        "extern const std::uint32_t blob_raw_size;\n"
        "extern const language_entry languages[];\n"
        "\n"
        "} // namespace embedded\n"
        "\n"
        f"}} // namespace {namespace}\n"
        "\n"
        "#endif // LOCALES_EMBEDDED_H\n"
    )


def build_source(namespace: str, keys, entries, default_language, blob, raw_size):
    key_rows = "\n".join(f"    &key::{key}," for key in keys)

    language_rows = "\n".join(
        f"    {{{c_string(code)}, {c_string(name_key)}, {offset}u}},"
        for code, name_key, offset in entries
    )

    bytes_text = byte_array(blob) if blob else "    0x00,"

    return (
        '#include "locales_embedded.h"\n'
        "\n"
        "#include <cstddef>\n"
        "#include <cstdint>\n"
        "\n"
        f"namespace {namespace} {{\n"
        "\n"
        "namespace embedded {\n"
        "\n"
        f"const std::size_t key_count = {len(keys)};\n"
        "\n"
        "const std::string_view *const keys[] = {\n"
        f"{key_rows}\n"
        "};\n"
        "\n"
        f"const std::string_view default_language = "
        f"{c_string(default_language)};\n"
        "\n"
        "const unsigned char blob[] = {\n"
        f"{bytes_text}\n"
        "};\n"
        "\n"
        "const std::uint32_t blob_size = static_cast<std::uint32_t>(sizeof(blob));\n"
        f"const std::uint32_t blob_raw_size = static_cast<std::uint32_t>({raw_size}u);\n"
        "\n"
        "const language_entry languages[] = {\n"
        f"{language_rows}\n"
        "};\n"
        "\n"
        "const std::size_t language_count =\n"
        "    sizeof(languages) / sizeof(languages[0]);\n"
        "\n"
        "} // namespace embedded\n"
        "\n"
        f"}} // namespace {namespace}\n"
    )


def write_if_changed(path: pathlib.Path, content: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    payload = content.encode("utf-8")

    if not path.is_file() or path.read_bytes() != payload:
        path.write_bytes(payload)


def main(argv: list[str]) -> int:
    if len(argv) < 6:
        sys.stderr.write(
            "usage: embed_locales.py <output.h> <output.cpp> <namespace> "
            "<default-code> <source>...\n"
        )

        return 1

    namespace = argv[3]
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
        build_header(namespace, common_keys, default_language),
    )

    write_if_changed(
        pathlib.Path(argv[2]),
        build_source(namespace, common_keys, entries, default_language, blob, len(raw)),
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
