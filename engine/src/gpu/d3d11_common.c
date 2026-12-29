#if defined(_WIN32)

// Direct3D and DXGI are dispatched through plain interface tables in C, so the
// interface ids are data symbols the engine links rather than compiler
// intrinsics. `INITGUID` makes this one translation unit define every GUID the
// SDK headers declare; the link line carries no dxguid library, and repeated
// definitions elsewhere would be weak selectany symbols.
#define INITGUID

#include <d3d11.h>
#include <dxgi1_2.h>
#include <guiddef.h>

#else

// Direct3D only exists on Windows; the declaration keeps this translation unit
// non-empty elsewhere.
extern int mano_d3d11_common_stub;

#endif
