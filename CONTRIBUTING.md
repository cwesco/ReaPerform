# Contributing

1. Fork the repository and create a feature branch (`git checkout -b feat/my-change`).
2. Keep real-time audio callback code (`OnAudioBuffer`) strictly lock-free and allocation-free.
3. Do not copy GPL-licensed code from Tracktion Engine into this repository; implement features cleanly against the REAPER SDK.
4. Verify builds on macOS (`arm64;x86_64`), Windows, or Linux before opening a pull request.
