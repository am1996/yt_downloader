@echo off
setlocal

echo === YouTube Downloader Packager ===

:: Make sure main.exe exists
if not exist main.exe (
    echo [-] main.exe not found. Run build.bat first.
    exit /b 1
)

:: Create dist folder
if exist dist rmdir /s /q dist
mkdir dist

:: Copy the app
echo [+] Copying main.exe...
copy main.exe dist\main.exe >nul

:: Copy README
copy README.md dist\README.md >nul

:: Download yt-dlp.exe if not already present
if not exist yt-dlp.exe (
    echo [+] Downloading yt-dlp.exe...
    powershell -Command "Invoke-WebRequest -Uri 'https://github.com/yt-dlp/yt-dlp/releases/latest/download/yt-dlp.exe' -OutFile 'yt-dlp.exe'"
    if not exist yt-dlp.exe (
        echo [-] Failed to download yt-dlp.exe. Add it manually to the dist folder.
        goto skip_ytdlp
    )
)
echo [+] Copying yt-dlp.exe...
copy yt-dlp.exe dist\yt-dlp.exe >nul
:skip_ytdlp

:: Download ffmpeg if not already present
if not exist ffmpeg.exe (
    echo [+] Downloading ffmpeg...
    powershell -Command "Invoke-WebRequest -Uri 'https://www.gyan.dev/ffmpeg/builds/ffmpeg-release-essentials.zip' -OutFile 'ffmpeg.zip'"
    if not exist ffmpeg.zip (
        echo [-] Failed to download ffmpeg. Add ffmpeg.exe manually to the dist folder.
        goto skip_ffmpeg
    )
    echo [+] Extracting ffmpeg.exe...
    :: Extract only ffmpeg.exe from the zip (it is inside a bin subfolder)
    powershell -Command "Add-Type -AssemblyName System.IO.Compression.FileSystem; $zip = [System.IO.Compression.ZipFile]::OpenRead('ffmpeg.zip'); $entry = $zip.Entries | Where-Object { $_.Name -eq 'ffmpeg.exe' } | Select-Object -First 1; [System.IO.Compression.ZipFileExtensions]::ExtractToFile($entry, 'ffmpeg.exe', $true); $zip.Dispose()"
    del ffmpeg.zip >nul 2>&1
)
if exist ffmpeg.exe (
    echo [+] Copying ffmpeg.exe...
    copy ffmpeg.exe dist\ffmpeg.exe >nul
)
:skip_ffmpeg

echo.
echo === Package complete ===
echo Contents of dist\:
dir /b dist
echo.
echo You can now zip the dist\ folder and share it.

endlocal
