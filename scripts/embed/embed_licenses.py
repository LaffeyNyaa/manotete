import pathlib
import sys
import zlib

LINE_BYTES = 16


def read_normalized(path: pathlib.Path) -> bytes:
    """Return the file's bytes with CRLF endings folded to LF, matching the
    normalization the previous cmake-only embedder applied."""
    return path.read_bytes().replace(b"\r\n", b"\n")


def c_string(value: str) -> str:
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def byte_array(value: bytes, indent: str) -> str:
    rows = []

    for start in range(0, len(value), LINE_BYTES):
        row = value[start : start + LINE_BYTES]
        joined = ", ".join(f"0x{byte:02x}" for byte in row)

        rows.append(f"{indent}{joined},")

    return "\n".join(rows)


def compress(raw: bytes) -> bytes:
    compressor = zlib.compressobj(9, zlib.DEFLATED, -15)
    blob = compressor.compress(raw) + compressor.flush()
    restored = zlib.decompressobj(-15).decompress(blob)

    if restored != raw:
        raise SystemExit("error: deflate round-trip check failed")

    return blob


HEADER = """#ifndef MANO_GAME_ABOUT_LICENSES_EMBEDDED_H
#define MANO_GAME_ABOUT_LICENSES_EMBEDDED_H

#include <stddef.h>
#include <stdint.h>

/// One embedded About document: its NUL-terminated file name and its byte
/// range in the blob.
typedef struct mano_about_embedded_license {
    const char *file;
    uint32_t offset;
    uint32_t raw_size;
} mano_about_embedded_license_t;

extern const mano_about_embedded_license_t
    mano_about_embedded_licenses[];
extern const size_t mano_about_embedded_license_count;
extern const unsigned char mano_about_licenses_blob[];
extern const uint32_t mano_about_licenses_blob_size;
extern const uint32_t mano_about_licenses_raw_size;

#endif // MANO_GAME_ABOUT_LICENSES_EMBEDDED_H
"""


def build_source(entries, blob: bytes, raw_size: int) -> str:
    rows = []
    cursor = 0

    for name, payload in entries:
        rows.append(f"    {{ {c_string(name)}, {cursor}u, {len(payload)}u }},")

        cursor += len(payload)

    table = "\n".join(rows)

    return (
        '#include "licenses_embedded.h"\n'
        "\n"
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "\n"
        "const unsigned char mano_about_licenses_blob[] = {\n"
        f"{byte_array(blob, '    ')}\n"
        "};\n"
        "\n"
        "const uint32_t mano_about_licenses_blob_size =\n"
        "    (uint32_t)sizeof(mano_about_licenses_blob);\n"
        f"const uint32_t mano_about_licenses_raw_size = {raw_size}u;\n"
        "\n"
        "const mano_about_embedded_license_t\n"
        "    mano_about_embedded_licenses[] = {\n"
        f"{table}\n"
        "};\n"
        "\n"
        "const size_t mano_about_embedded_license_count =\n"
        "    sizeof(mano_about_embedded_licenses) /\n"
        "    sizeof(mano_about_embedded_licenses[0]);\n"
    )


def write_if_changed(path: pathlib.Path, content: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    payload = content.encode("utf-8")

    if not path.is_file() or path.read_bytes() != payload:
        path.write_bytes(payload)


def main(argv: list[str]) -> int:
    if len(argv) < 4:
        sys.stderr.write("usage: embed_licenses.py <output.h> <output.c> <source>...\n")

        return 1

    sources = [pathlib.Path(argument) for argument in argv[3:]]
    entries = [(source.name, read_normalized(source)) for source in sources]
    raw = b"".join(payload for _, payload in entries)
    blob = compress(raw)

    if not blob:
        raise SystemExit("error: embedded license set is empty")

    write_if_changed(pathlib.Path(argv[1]), HEADER)
    write_if_changed(pathlib.Path(argv[2]), build_source(entries, blob, len(raw)))

    sys.stdout.write(
        f"embedded {len(entries)} About documents: "
        f"{len(raw)} -> {len(blob)} bytes\n"
    )

    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
