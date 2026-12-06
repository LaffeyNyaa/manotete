# Release

## Pipeline

- `.github/workflows/release.yml` runs only on a pushed tag that starts with `v`; nothing else triggers it. The tag must equal the version in the top-level CMake `project` declaration (`v0.2.0` for `0.2.0`), and a mismatch fails the run before anything is built.
- One run builds every package without local inference: no speech or translation model is downloaded and `--inference` is never passed. Every build job checks out the repository's Git LFS assets. Windows builds with a pinned LLVM/Clang (23.1.6) on `windows-2025`, because the runner's bundled Clang is older than the MSVC STL requires, Linux with Clang on `ubuntu-24.04`, and Android on `ubuntu-24.04` with a pinned NDK, then publishes a GitHub Release holding `manotete-<version>-windows-x64.zip`, `manotete-<version>-linux-x64.tar.gz` and `manotete-<version>-android-arm64.apk`; no package carries separate license files — every binary compiles the texts and the written source offer into its About screen, and the release publishes GitHub's source archives of the same tag next to the game packages, so the complete corresponding source travels with every distribution. The Docker job disables the build record upload (`DOCKER_BUILD_RECORD_UPLOAD: false`) because the release job publishes every artifact of the run and would otherwise attach that record next to the packages. Both desktop binaries link every dependency statically; the Linux one needs glibc 2.39 or newer (the Ubuntu 24.04 baseline), and only the windowed game additionally loads the system X11, Wayland and OpenGL libraries at runtime, so the headless server needs nothing beyond the base system.
- The same run builds the headless server image for `linux/amd64` and pushes it to `ghcr.io/laffeynyaa/manotete` as both the version and `latest`. The image builds the game from source inside `ubuntu:24.04` through `docker/Dockerfile` with the repository root as its build context (CI passes `file: docker/Dockerfile` and `context: .`), so the root `.dockerignore` applies; build one locally from the repository root with `docker build -f docker/Dockerfile .`. vcpkg is checked out at the `vcpkg.json` baseline passed as `VCPKG_COMMIT`, and the workflow caches the vcpkg build and downloads between runs. Because GitHub release downloads have failed intermittently with a nonstandard HTTP 618, each job reuses the runner image's preinstalled vcpkg tool when present instead of downloading one, and the container retries the bootstrap download before falling back to building vcpkg-tool from its pinned source archive. The Ubuntu package mirrors have failed intermittently in the same way, sometimes leaving `apt-get update` with empty package lists, so the Linux job and both container stages rewrite the apt sources to the Azure-local Ubuntu mirror (falling back to the default mirror on the last attempt) and retry the update together with the install before giving up.
- Re-running a failed workflow for the same tag updates the release assets in place instead of failing on the existing release.

## Signing secrets

The Android build always signs, so the repository needs two secrets under `Settings → Secrets and variables → Actions`:

- `ANDROID_KEYSTORE_BASE64`: the keystore file encoded as one base64 line.
- `ANDROID_KEYSTORE_PASSWORD`: the store password. The workflow signs the APK with alias `manotete` and the store password as the key password.

Create the keystore once, keeping it out of the repository:

```sh
keytool -genkeypair -v -keystore manotete-release.keystore -alias manotete \
  -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Manotete,O=LaffeyNyaa,C=CN" \
  -storepass "$PASSWORD" -keypass "$PASSWORD"
base64 -w0 manotete-release.keystore
```

On PowerShell, encode with `[Convert]::ToBase64String([IO.File]::ReadAllBytes("manotete-release.keystore"))`. The alias must be `manotete` and the key password must equal the store password, because the Gradle signing block and the build script both use those values.

## Android data retention

- Uninstalling through system Settings keeps the app's data by default: `android:hasFragileUserData="true"` makes Android 10+ offer the system uninstall dialog's `Keep app data` toggle. The flag is ignored on Android 9, and Play Store or `adb uninstall` never keep data. Kept data only survives a reinstall signed with the same `manotete` key; the package stays half-uninstalled until the data is dropped or the app is removed for good. Some OEM builds hide the toggle, so the backup rules below stay necessary.
- `apps/android/app/src/main/res/xml/backup_rules.xml` (`android:fullBackupContent`) covers Auto Backup and device transfer on Android 11 and lower; `data_extraction_rules.xml` (`android:dataExtractionRules`) covers cloud backup and device-to-device transfer on Android 12 and up, where the old attribute is ignored. Both include every user-data domain the app uses and exclude nothing; keep them in sync when adding storage.
- Google Drive Auto Backup is capped at 25 MB per app: over the quota the whole cloud backup is skipped, not partly stored. Characters, maps and recordings can reach that, while device-to-device transfer has no quota. The local keep-data toggle has no quota either. Data lives under the app's internal files directory, so the `file` domain covers it; `cache/` and `no_backup/` are always excluded by the platform and hold only regenerable content-addressed downloads.

## GHCR

- Packages pushed with the run's `GITHUB_TOKEN` start private. Open the package page once after the first run and switch its visibility to `Public`, so `docker compose pull` works without a login; private pulls need `docker login ghcr.io` with a token that has `read:packages`.

## Headless server container

- `docker-compose.yml` at the repository root pulls the published image and runs `manotete --map <MANO_MAP>`: no window, renderer, audio device or inference module is created. Every option is read from the root `.env`, and the compose file publishes the room's UDP port (`MANO_PORT`); run `docker compose up -d` from the repository root, where `env_file` and the `./data`, `./maps` and `./characters` volumes resolve.
- Before the first start, create the folders and hand `./data` to the service user: `mkdir -p data maps characters && sudo chown 1000:1000 data`. Then `cp .env.example .env`, set `MANO_MAP`, and run `docker compose up -d`; Docker creates a missing `./data` as root, which the container then cannot write. `docker compose logs -f` follows the server log, which is also written under the data volume.
- The container rewrites `<data>/Manotete/Manotete/settings.json` from `.env` on every start, mirroring the new-game options plus the `MANO_LANGUAGE` interface and log language (default `en`), so `.env` stays the single source of truth.
- `./data` holds the user data directory (`maps/`, `characters/`, `cache/`, `logs/`); `./maps` and `./characters` are read-only drop folders for packages. Every `.manomap` and `.manocharacter` there is imported on start: an unchanged package is left alone, and a package whose contents changed replaces the copy in the volume, rolling back to the previous copy when the import fails. A package lands in `maps/<name>` or `characters/<name>` under its manifest's display name, which is also the entity's id and must be a usable folder name; two mounted packages sharing a name replace each other, because the game refuses an import that would collide. `MANO_ROLES` names host characters by display name (the `characters/<name>` folder taken from the package's `manifest.json`).
- Removing a package from a drop folder does not remove the imported copy from the volume; delete `<data>/Manotete/Manotete/maps/<name>` to drop it from the server's map list.
- Speech synthesis, auto translation and their online configuration work as on the new-game screen, but only through the online backend: a stage whose key or model is missing is disabled with a warning instead of falling back to local inference. An empty model means the provider default (DashScope `cosyvoice-v3.5-plus` and `qwen-mt-plus`, Fish `s3-pro`, TokenHub `hy-mt3-lite`). `DASHSCOPE_API_KEY` reaches both stages without editing the settings; `FISH_API_KEY` supplies Fish, and when the translation or computer-player provider is TokenHub, `TOKENHUB_API_KEY` supplies its key instead.
- Computer players have their own `MANO_BOTS`, `MANO_BOTS_PROVIDER`, `MANO_BOTS_MODEL` and `MANO_BOTS_KEY` block in `.env`: any provider works, and an empty model falls back to `qwen3.8-flash` on DashScope, `hy4-flash` on TokenHub and `deepseek-flash` on DeepSeek. The key falls back to `DASHSCOPE_API_KEY`, `TOKENHUB_API_KEY` or `DEEPSEEK_API_KEY` by provider. A headless room has no local admin client, so set `MANO_ADMIN_PASSWORD` to be able to log in from a game client and add the bots; the entrypoint warns at startup when bots are enabled without a key or without an admin password.
- The entrypoint also warns when an enabled speech or translation stage has no key, and when `MANO_ROLES` is empty, so a misconfigured room shows the reason in the startup log. `MANO_CAPACITY` is clamped by the engine to 1–32 rather than rejected here.
- The service runs as uid/gid `1000`; set `MANO_UID` and `MANO_GID` to the host owner of `./data` when they differ, and `docker compose pull` upgrades after a new tag.
