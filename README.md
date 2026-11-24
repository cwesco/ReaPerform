# REAPER Clip Launcher (`reaper_clip_launcher`)

Native C++/Objective-C++ REAPER extension providing an Ableton/Bitwig-style clip and scene launcher floating panel for macOS Apple Silicon (`arm64`).

## Build (macOS `arm64`)

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DREAPER_SDK_DIR=/path/to/sdk
cmake --build build --config Release
codesign --force --sign - build/reaper_clip_launcher.dylib
```

## Install

Copy `reaper_clip_launcher.dylib` directly into `~/Library/Application Support/REAPER/UserPlugins/` and run:

```bash
xattr -cr ~/Library/Application\ Support/REAPER/UserPlugins/reaper_clip_launcher.dylib
codesign --force --sign - ~/Library/Application\ Support/REAPER/UserPlugins/reaper_clip_launcher.dylib
```
