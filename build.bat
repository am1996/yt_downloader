@echo off
setlocal

echo === YouTube Downloader Build Script ===

:: Try MSVC first (cl.exe)
where cl >nul 2>&1
if %ERRORLEVEL% == 0 (
    echo [+] Found MSVC compiler
    rc app.rc
    cl main.cpp app.res user32.lib gdi32.lib shell32.lib ole32.lib comctl32.lib /Fe:main.exe /link /SUBSYSTEM:WINDOWS
    if %ERRORLEVEL% == 0 (
        echo [+] Build successful: main.exe
    ) else (
        echo [-] Build failed
        exit /b 1
    )
    goto done
)

:: Fall back to MinGW g++
where g++ >nul 2>&1
if %ERRORLEVEL% == 0 (
    echo [+] Found MinGW g++ compiler
    windres app.rc -o app.res
    g++ main.cpp app.res -o main.exe -mwindows -luser32 -lgdi32 -lshell32 -lole32 -lcomctl32
    if %ERRORLEVEL% == 0 (
        echo [+] Build successful: main.exe
    ) else (
        echo [-] Build failed
        exit /b 1
    )
    goto done
)

echo [-] No compiler found. Install Visual Studio or MinGW-w64 and add to PATH.
exit /b 1

:done
endlocal
