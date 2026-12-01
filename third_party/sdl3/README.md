# SDL 3 for Android (vendored Java sources)

Vendored Java support layer for SDL 3 on Android (`org.libsdl.app` package),
used by the Gradle build via `java.srcDir` in `apps/android/app/build.gradle`.

- Upstream: SDL 3.4.20, path `android-project/app/src/main/java/org/libsdl/app/`
  (https://github.com/libsdl-org/SDL).
- Files here are vendored UNMODIFIED.

Verify or re-sync against an upstream checkout:

`diff -r <upstream>/android-project/app/src/main/java/org/libsdl/app third_party/sdl3/android/java/org/libsdl/app`

License: SDL zlib license; see `THIRD-PARTY-NOTICES.md` at the repository root.
