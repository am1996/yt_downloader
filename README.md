# YouTube Downloader

A Windows GUI app to download YouTube videos and playlists as MP4 or MP3.

---

## Runtime Dependencies

These must be present on the machine running the app:

| Dependency | Version  | Purpose                                      | Download |
|------------|----------|----------------------------------------------|----------|
| yt-dlp     | latest   | Downloads YouTube videos/playlists           | https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe |
| ffmpeg     | latest   | Merges video+audio streams, converts to MP3  | https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip |

Both `yt-dlp.exe` and `ffmpeg.exe` must either be:
- In your system `PATH`, **or**
- Placed in the same folder as `main.exe`

---

## Build Dependencies

| Dependency | Purpose                        | Download |
|------------|--------------------------------|----------|
| MSVC (cl)  | C++ compiler (comes with Visual Studio) | https://visualstudio.microsoft.com/downloads/ |

Or use MinGW/GCC:

| Dependency | Purpose          | Download |
|------------|------------------|----------|
| MinGW-w64  | GCC for Windows  | https://winlibs.com |

---

## Build Instructions

### Option 1 — Using the build script (recommended)
Double-click `build.bat` or run it from a Developer Command Prompt.

### Option 2 — MSVC manually
Open a **Developer Command Prompt for VS** and run:
```
rc app.rc
cl main.cpp app.res user32.lib gdi32.lib shell32.lib ole32.lib comctl32.lib /link /SUBSYSTEM:WINDOWS
```

### Option 3 — MinGW/GCC
```
windres app.rc -o app.res
g++ main.cpp app.res -o main.exe -mwindows -luser32 -lgdi32 -lshell32 -lole32 -lcomctl32
```

---

## Packaging

Run `package.bat` to create a `dist\` folder containing:
- `main.exe` — the compiled app
- `yt-dlp.exe` — downloader backend
- `ffmpeg.exe` — audio/video processor
- `README.md` — this file

The `dist\` folder is self-contained and can be zipped and shared.
