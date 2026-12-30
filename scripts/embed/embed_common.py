import pathlib
import zlib

LINE_BYTES = 16


class EmbedError(Exception):
    pass


def c_string(value: str) -> str:
    return '"' + value.replace("\\", "\\\\").replace('"', '\\"') + '"'


def byte_array(value: bytes, indent: str = "    ") -> str:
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
        raise EmbedError("deflate round-trip check failed")

    return blob


def write_if_changed(path: pathlib.Path, content: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    payload = content.encode("utf-8")

    if not path.is_file() or path.read_bytes() != payload:
        path.write_bytes(payload)
