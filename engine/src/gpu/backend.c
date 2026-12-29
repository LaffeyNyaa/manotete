// The platform's ops table is selected by `backend_d3d11.c` on Windows and by
// `backend_gl.c` elsewhere; the declaration keeps this translation unit
// non-empty in a build that compiles every backend source.
extern int mano_backend_stub;
