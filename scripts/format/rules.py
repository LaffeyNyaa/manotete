from __future__ import annotations

from format.cpp import (
    _cpp_close_edge,
    _cpp_open_edge,
    _cpp_tail,
    _cpp_top,
    _read_cpp,
    _scan_cpp_units,
)

from format.cmake import _read_cmake, _scan_cmake_units

from format.lexer import (
    _block_close_edge,
    _block_open_edge,
    _block_tail,
    _block_top,
)

from format.model import _Rules
from format.python import _read_python, _scan_python_units

CPP_RULES: _Rules = _Rules(
    read=_read_cpp,
    units=_scan_cpp_units,
    top=_cpp_top,
    tail=_cpp_tail,
    open_edge=_cpp_open_edge,
    close_edge=_cpp_close_edge,
)


CMAKE_RULES: _Rules = _Rules(
    read=_read_cmake,
    units=_scan_cmake_units,
    top=_block_top,
    tail=_block_tail,
    open_edge=_block_open_edge,
    close_edge=_block_close_edge,
)


PYTHON_RULES: _Rules = _Rules(
    read=_read_python,
    units=_scan_python_units,
    top=_block_top,
    tail=_block_tail,
    open_edge=_block_open_edge,
    close_edge=_block_close_edge,
)


_RULES_BY_KEY: dict[str, _Rules] = {
    "cpp": CPP_RULES,
    "cmake": CMAKE_RULES,
    "python": PYTHON_RULES,
}
