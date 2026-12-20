vcpkg_from_github(
    OUT_SOURCE_PATH
    SOURCE_PATH
    REPO
    libsdl-org/SDL
    REF
    "release-${VERSION}"
    SHA512
    8b2c4596f51a2e49e0b54629f440b17952562ec0d403e7852b0148487c89a0f2a28cfe0e700a6bb3278b0191d3eff30b5e0cddc2498783180c16806d4b943173
    HEAD_REF
    main
    PATCHES
    fix-freebsd.patch
    static-no-dynapi.patch
    static-no-subsystem-refs.patch
    static-no-surface-refs.patch)

string(COMPARE EQUAL "${VCPKG_LIBRARY_LINKAGE}" "static" SDL_STATIC)
string(COMPARE EQUAL "${VCPKG_LIBRARY_LINKAGE}" "dynamic" SDL_SHARED)
string(COMPARE EQUAL "${VCPKG_CRT_LINKAGE}" "static" FORCE_STATIC_VCRT)

# A static link has no library to dlopen, so the dynapi forwarding table only
# costs size and, because it takes the address of every entry point, drags every
# subsystem into the executable no matter what the game calls.
if(VCPKG_LIBRARY_LINKAGE STREQUAL "static")
    string(APPEND VCPKG_C_FLAGS " -DSDL_DYNAMIC_API=0")
    string(APPEND VCPKG_CXX_FLAGS " -DSDL_DYNAMIC_API=0")
endif()

# A static Windows link has no caller for the 2D surface layer: the renderer is
# Direct3D, the toolkit records its own vertex stream, and the window icon comes
# from the executable's resources, yet a handful of unguarded internal
# references inside SDL keep the blit, conversion and image-decoding code alive.
# The patch behind this macro drops only those references, and only on the
# platform that never reaches them, so the Android and Linux builds keep
# upstream behaviour -- app.cpp builds its icon surface on the non-Windows
# branch.
if(VCPKG_LIBRARY_LINKAGE STREQUAL "static" AND VCPKG_TARGET_IS_WINDOWS)
    string(APPEND VCPKG_C_FLAGS " -DSDL_VIDEO_NO_SURFACE_API")
    string(APPEND VCPKG_CXX_FLAGS " -DSDL_VIDEO_NO_SURFACE_API")
endif()

vcpkg_check_features(
    OUT_FEATURE_OPTIONS
    FEATURE_OPTIONS
    FEATURES
    alsa
    SDL_ALSA
    dbus
    SDL_DBUS
    ibus
    SDL_IBUS
    vulkan
    SDL_VULKAN
    wayland
    SDL_WAYLAND
    x11
    SDL_X11
    libusb
    SDL_HIDAPI_LIBUSB)

if(VCPKG_TARGET_IS_EMSCRIPTEN)
    vcpkg_check_features(OUT_FEATURE_OPTIONS EMSCRIPTEN_FEATURE_OPTIONS
                         FEATURES emscripten-pthreads SDL_PTHREADS)

    vcpkg_list(APPEND FEATURE_OPTIONS "${EMSCRIPTEN_FEATURE_OPTIONS}")
endif()

if("macos-keyboard-grab" IN_LIST FEATURES)
    # SDL only disables the system shortcuts in SDL_SetWindowKeyboardGrab() on
    # macOS if SDL_MAC_NO_SANDBOX is defined
    string(APPEND VCPKG_C_FLAGS " -DSDL_MAC_NO_SANDBOX")
    string(APPEND VCPKG_CXX_FLAGS " -DSDL_MAC_NO_SANDBOX")
endif()

if("x11" IN_LIST FEATURES)
    # The build-deps list that docker and the CI job install from carries the
    # X11/Wayland/ibus development packages, so this note is informational on
    # the environments this repository builds in; SDL would otherwise drop the
    # backend silently when the headers are missing.
    message(
        STATUS
            "feature x11 needs the Xorg development packages (libx11-dev libxft-dev libxext-dev)"
    )
endif()

if("wayland" IN_LIST FEATURES)
    message(
        STATUS
            "feature wayland needs the Wayland development packages (libwayland-dev libxkbcommon-dev libegl1-mesa-dev)"
    )
endif()

if("ibus" IN_LIST FEATURES)
    message(
        STATUS
            "feature ibus needs the ibus development package (libibus-1.0-dev)")
endif()

if("libusb" IN_LIST FEATURES)
    if(VCPKG_LIBRARY_LINKAGE STREQUAL "dynamic")
        vcpkg_list(APPEND FEATURE_OPTIONS "-DSDL_HIDAPI_LIBUSB_SHARED=ON")
    else()
        vcpkg_list(APPEND FEATURE_OPTIONS "-DSDL_HIDAPI_LIBUSB_SHARED=OFF")
    endif()
endif()

# A Linux static build that selects no audio backend runs mute with no warning,
# so give it the two backends that reach every desktop this game ships to:
# native ALSA, and PulseAudio, which PipeWire desktops also expose through
# pipewire-pulse.  Both dlopen() their client library (SDL_DEPS_SHARED is on
# here), so they cost the driver object alone and add nothing to link, yet both
# still need their development headers at build time or SDL quietly leaves the
# driver out.  Jack and sndio would ask for more packages for no extra reach.
# PipeWire's own driver stays off on purpose: sdlchecks.cmake globs
# src/camera/pipewire whenever it finds that backend, so enabling it would
# smuggle a camera driver into a build that has cameras switched off.
if(VCPKG_TARGET_IS_LINUX)
    vcpkg_list(APPEND FEATURE_OPTIONS -DSDL_ALSA=ON -DSDL_PULSEAUDIO=ON)
endif()

if(VCPKG_TARGET_IS_LINUX
   AND NOT "x11" IN_LIST FEATURES
   AND NOT "wayland" IN_LIST FEATURES)
    message(
        WARNING
            "The selected features don't allow sdl3 to create windows, which is usually unintentional. You can get windowing support by installing the x11 and/or wayland features."
    )
endif()

vcpkg_cmake_configure(
    SOURCE_PATH
    "${SOURCE_PATH}"
    OPTIONS
    ${FEATURE_OPTIONS}
    -DSDL_STATIC=${SDL_STATIC}
    -DSDL_SHARED=${SDL_SHARED}
    -DSDL_FORCE_STATIC_VCRT=${FORCE_STATIC_VCRT}
    -DSDL_LIBC=ON
    # Prevent host-installed Unix libraries from silently changing SDL's
    # capabilities.
    -DSDL_FRIBIDI=OFF
    -DSDL_JACK=OFF
    -DSDL_KMSDRM=OFF
    -DSDL_LIBTHAI=OFF
    -DSDL_LIBUDEV=OFF
    -DSDL_LIBURING=OFF
    -DSDL_ROCKCHIP=OFF
    -DSDL_RPI=OFF
    -DSDL_SNDIO=OFF
    -DSDL_WAYLAND_LIBDECOR=OFF
    -DSDL_TEST_LIBRARY=OFF
    -DSDL_TESTS=OFF
    -DSDL_X11_XCURSOR=OFF
    -DSDL_X11_XDBE=OFF
    -DSDL_X11_XFIXES=OFF
    -DSDL_X11_XINPUT=OFF
    -DSDL_X11_XRANDR=OFF
    -DSDL_X11_XSHAPE=OFF
    -DSDL_X11_XSCRNSAVER=OFF
    -DSDL_X11_XSYNC=OFF
    -DSDL_X11_XTEST=OFF
    -DSDL_INSTALL_CMAKEDIR_ROOT=share/${PORT}
    # Specifying the revision skips the need to use git to determine a version
    -DSDL_REVISION=vcpkg
    -DSDL_RENDER=OFF
    -DSDL_GPU=OFF
    -DSDL_OPENGL=ON
    -DSDL_OPENGLES=ON
    -DSDL_JOYSTICK=OFF
    -DSDL_HAPTIC=OFF
    -DSDL_HIDAPI=OFF
    -DSDL_SENSOR=OFF
    -DSDL_POWER=OFF
    -DSDL_CAMERA=OFF
    # Offscreen and the dummy driver only substitute for a machine that has no
    # display at all; the game always opens a real window and the headless
    # server mode never initializes the video subsystem.
    -DSDL_OFFSCREEN=OFF
    -DSDL_DUMMYVIDEO=OFF
    # The disk writer is SDL's own capture driver and the dummy device answers
    # only where no real output exists: the game records through its own
    # pipeline and the headless server mode never initializes audio.
    -DSDL_DISKAUDIO=OFF
    -DSDL_DUMMYAUDIO=OFF
    # The tray subsystem backs an in-game tray icon the game never creates,
    # unlike the dialog subsystem, which serves the file pickers.
    -DSDL_TRAY=OFF
    # Locale, storage and process have no callers anywhere in the engine or the
    # game; the dialog keep above is the only optional subsystem with a caller
    # besides audio, video, events, clipboard, filesystem and threads.
    -DSDL_LOCALE=OFF
    -DSDL_STORAGE=OFF
    -DSDL_PROCESS=OFF
    -DSDL_DIRECTX=OFF
    MAYBE_UNUSED_VARIABLES
    SDL_FORCE_STATIC_VCRT
    SDL_DIRECTX)

vcpkg_cmake_install()
vcpkg_cmake_config_fixup()

file(REMOVE_RECURSE "${CURRENT_PACKAGES_DIR}/debug/include"
     "${CURRENT_PACKAGES_DIR}/debug/share")

vcpkg_copy_pdbs()
vcpkg_fixup_pkgconfig()

file(INSTALL "${CMAKE_CURRENT_LIST_DIR}/usage"
     DESTINATION "${CURRENT_PACKAGES_DIR}/share/${PORT}")

vcpkg_install_copyright(
    FILE_LIST
    "${SOURCE_PATH}/LICENSE.txt"
    "${SOURCE_PATH}/src/hidapi/LICENSE-bsd.txt"
    "${SOURCE_PATH}/src/video/stb_image.h"
    "${SOURCE_PATH}/src/video/yuv2rgb/LICENSE"
    "${SOURCE_PATH}/include/SDL3/SDL_opengles2_gl2.h"
    "${SOURCE_PATH}/include/SDL3/SDL_opengles2_gl2platform.h"
    COMMENT
    "SDL_opengles2_gl2platform.h is licensed under Apache-2.0; see https://www.apache.org/licenses/LICENSE-2.0."
)
