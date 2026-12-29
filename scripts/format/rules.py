import format.c
import format.cmake
import format.lexer
import format.model
import format.python

C_RULES: format.model._Rules = format.model._Rules(
    read=format.c._read_c,
    units=format.c._scan_c_units,
    top=format.c._c_top,
    tail=format.c._c_tail,
    open_edge=format.c._c_open_edge,
    close_edge=format.c._c_close_edge,
    list_gap=format.c._c_list_gap,
    row_gap=format.c._c_row_gap,
    flat_bodies=format.c._c_flat_bodies,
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
    "c": C_RULES,
    "cmake": CMAKE_RULES,
    "python": PYTHON_RULES,
}
