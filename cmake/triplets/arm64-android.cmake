set(VCPKG_TARGET_ARCHITECTURE arm64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE dynamic)
set(VCPKG_CMAKE_SYSTEM_NAME Android)
set(VCPKG_MAKE_BUILD_TRIPLET "--host=aarch64-linux-android")

# An empty environment here silently builds the chainload path as
# "/build/cmake/android.toolchain.cmake" and fails deep inside a port build, so
# stop at once with where the value must come from.
if(NOT DEFINED ENV{ANDROID_NDK_HOME} OR "$ENV{ANDROID_NDK_HOME}" STREQUAL "")
    message(
        FATAL_ERROR
            "The arm64-android triplet needs ANDROID_NDK_HOME to point at an installed NDK; "
            "build through scripts/Build.cmake --android, which sets it, or export it yourself."
    )
endif()

set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE
    "$ENV{ANDROID_NDK_HOME}/build/cmake/android.toolchain.cmake")

# 16 KB page sizes are a Google Play requirement for apps targeting API 35+, and
# the NDK's linker still defaults to 4 KB, so every shared library the APK
# stages must align explicitly.
set(VCPKG_LINKER_FLAGS "-Wl,-z,max-page-size=16384")

set(VCPKG_CMAKE_CONFIGURE_OPTIONS "-DANDROID_ABI=arm64-v8a"
                                  "-DANDROID_PLATFORM=android-21")
