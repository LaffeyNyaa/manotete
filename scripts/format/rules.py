import format.cmake
import format.cpp
import format.lexer
import format.model
import format.python

CPP_RULES: format.model._Rules = format.model._Rules(
    read=format.cpp._read_cpp,
    units=format.cpp._scan_cpp_units,
    top=format.cpp._cpp_top,
    tail=format.cpp._cpp_tail,
    open_edge=format.cpp._cpp_open_edge,
    close_edge=format.cpp._cpp_close_edge,
    list_gap=format.cpp._cpp_list_gap,
    row_gap=format.cpp._cpp_row_gap,
    flat_bodies=format.cpp._cpp_flat_bodies,
)


CMAKE_RULES: format.model._Rules = format.model._Rules(
    read=format.cmake._read_cmake,
    units=format.cmake._scan_cmake_units,
    top=format.lexer._block_top,
    tail=format.lexer._block_tail,
    open_edge=format.lexer._block_open_edge,
    close_edge=format.lexer._block_close_edge,
)


PYTHON_RULES: format.model._Rules = format.model._Rules(
    read=format.python._read_python,
    units=format.python._scan_python_units,
    top=format.lexer._block_top,
    tail=format.lexer._block_tail,
    open_edge=format.lexer._block_open_edge,
    close_edge=format.lexer._block_close_edge,
)


_RULES_BY_KEY: dict[str, format.model._Rules] = {
    "cpp": CPP_RULES,
    "cmake": CMAKE_RULES,
    "python": PYTHON_RULES,
}
