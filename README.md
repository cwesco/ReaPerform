# REAPER Clip Launcher

A C++ REAPER extension providing a dockable clip/scene launcher matrix with a lock-free audio-thread beat quantisation hook.

## Repository Structure

```text
reaper_clip_launcher/
├── .github/
│   └── workflows/
│       └── build.yml          # Multi-OS CI build (macOS universal, Windows x64, Linux)
├── include/
│   └── clip_launcher.h        # Quantisation math, grid state models, and lock-free sync structs
├── src/
│   └── clip_launcher_ext.cpp  # REAPER plugin entrypoint, audio hook, and dockable SWELL/Win32 UI
├── .gitignore
├── CMakeLists.txt
├── CONTRIBUTING.md
├── LICENSE
└── README.md
```

## Local Build

1. Fetch the REAPER SDK and WDL headers into `./sdk`:

```bash
mkdir -p sdk
git clone --depth 1 https://github.com/justinfrankel/reaper-sdk.git /tmp/reaper-sdk
git clone --depth 1 https://github.com/justinfrankel/WDL.git /tmp/WDL
cp -r /tmp/reaper-sdk/sdk/* sdk/
mkdir -p sdk/WDL
cp -r /tmp/WDL/WDL/* sdk/WDL/
```

2. Configure and compile:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DREAPER_SDK_DIR=sdk
cmake --build build --config Release
```

3. Install the resulting binary (`reaper_clip_launcher.dylib` on macOS, `reaper_clip_launcher.dll` on Windows, or `reaper_clip_launcher.so` on Linux) into REAPER's `UserPlugins` directory and restart REAPER.
4. Open the Actions list (`?`) and run **Clip Launcher: Toggle Dockable Window**.

## GitHub Actions CI

Pushing to `main` or opening a pull request automatically runs `.github/workflows/build.yml` across macOS (`arm64;x86_64`), Windows (`x64`), and Linux (`x86_64`), uploading compiled plugin artifacts for each platform.
