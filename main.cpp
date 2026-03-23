// Link against Windows UI library
#pragma comment(lib, "user32.lib")
// Link against GDI library for drawing functions
#pragma comment(lib, "gdi32.lib")
// Link against Shell library for folder browser dialog
#pragma comment(lib, "shell32.lib")
// Link against COM library for CoInitialize/CoUninitialize
#pragma comment(lib, "ole32.lib")
// Link against Common Controls library for the tab control
#pragma comment(lib, "comctl32.lib")
// Tell the linker to build a GUI app (no console window)
#pragma comment(linker, "/SUBSYSTEM:WINDOWS")

#include <windows.h>
#include <commctrl.h>
#include <shlobj.h>
#include <string>

// --- Control IDs ---
#define ID_TAB           100  // Tab control
#define ID_URL_EDIT      101  // URL input (single video tab)
#define ID_PL_URL_EDIT   102  // URL input (playlist tab)
#define ID_BROWSE_BTN    103  // Browse folder button
#define ID_DOWNLOAD_BTN  104  // Download button
#define ID_STATUS_LABEL  105  // Status text at the bottom
#define ID_FOLDER_LABEL  106  // Selected folder path label
#define ID_RADIO_VIDEO   107  // Video format radio button
#define ID_RADIO_MP3     108  // MP3 format radio button
#define ID_QUALITY_COMBO 109  // Video quality dropdown
#define TIMER_ANIM       201  // Timer ID for progress bar animation

// Custom message posted by the download thread when yt-dlp exits
#define WM_DOWNLOAD_DONE (WM_APP + 1)

// --- Globals ---
static std::string g_folder;       // User-selected download folder
static HWND g_hwnd;                // Main window handle
static HWND g_hProgress;           // Custom animated progress bar handle
static bool g_animating = false;   // Whether the progress bar is animating
static int  g_animPos   = 0;       // Current x position of the animated block
static HANDLE g_hProcess = NULL;   // Handle to the running yt-dlp process

// Handles to tab page panels (child windows that act as tab pages)
static HWND g_hTabSingle   = NULL;
static HWND g_hTabPlaylist = NULL;

// Data passed to the download thread
struct DownloadArgs {
    std::string url;      // YouTube URL to download
    std::string folder;   // Output folder path
    std::string quality;  // yt-dlp -f format string (video only)
    bool mp3;             // true = extract MP3, false = download video
    bool playlist;        // true = allow playlist, false = single video only
};

// -----------------------------------------------------------------------
// Custom progress bar — draws an animated sliding blue block
// -----------------------------------------------------------------------
LRESULT CALLBACK ProgressProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc; GetClientRect(hwnd, &rc);

        // White background
        FillRect(hdc, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));
        // Gray border
        FrameRect(hdc, &rc, (HBRUSH)GetStockObject(GRAY_BRUSH));

        if (g_animating) {
            int w      = rc.right - rc.left;   // Total bar width
            int blockW = w / 4;                // Sliding block is 1/4 of total width
            // Wrap the position so the block loops from left to right
            int x = g_animPos % (w + blockW) - blockW;
            RECT bar = { x, rc.top + 1, x + blockW, rc.bottom - 1 };
            HBRUSH hbr = CreateSolidBrush(RGB(0, 120, 215)); // Windows blue
            FillRect(hdc, &bar, hbr);
            DeleteObject(hbr);
        }
        EndPaint(hwnd, &ps);
        return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// -----------------------------------------------------------------------
// Download thread — runs yt-dlp without blocking the UI
// -----------------------------------------------------------------------
DWORD WINAPI DownloadThread(LPVOID param) {
    DownloadArgs* args = (DownloadArgs*)param;

    // --no-playlist restricts to a single video; omit it for playlist mode
    std::string playlistFlag = args->playlist ? "" : "--no-playlist ";

    std::string cmd;
    if (args->mp3) {
        // Extract audio and convert to MP3
        cmd = "yt-dlp " + playlistFlag + "-x --audio-format mp3 \""
            + args->url + "\" -o \"" + args->folder + "\\%(title)s.%(ext)s\"";
    } else {
        // Download video with the chosen quality, merge into mp4
        cmd = "yt-dlp " + playlistFlag + "-f \"" + args->quality
            + "\" --merge-output-format mp4 \""
            + args->url + "\" -o \"" + args->folder + "\\%(playlist_index)s - %(title)s.%(ext)s\"";
    }
    delete args;

    STARTUPINFOA si = {}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi = {};
    DWORD result = 1;

    if (CreateProcessA(NULL, (LPSTR)cmd.c_str(), NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        g_hProcess = pi.hProcess;
        WaitForSingleObject(pi.hProcess, INFINITE);
        GetExitCodeProcess(pi.hProcess, &result);
        g_hProcess = NULL;
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    } else {
        result = 2; // CreateProcess failed — yt-dlp likely not in PATH
    }

    PostMessageA(g_hwnd, WM_DOWNLOAD_DONE, result, 0);
    return 0;
}

// -----------------------------------------------------------------------
// Opens a folder picker and stores the result in g_folder
// -----------------------------------------------------------------------
void BrowseFolder(HWND hwnd) {
    BROWSEINFOA bi = {};
    bi.hwndOwner = hwnd;
    bi.lpszTitle = "Select download folder";
    bi.ulFlags   = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;
    LPITEMIDLIST pidl = SHBrowseForFolderA(&bi);
    if (pidl) {
        char path[MAX_PATH];
        if (SHGetPathFromIDListA(pidl, path)) {
            g_folder = path;
            // Update the folder label on the main window
            SetDlgItemTextA(hwnd, ID_FOLDER_LABEL, path);
        }
        CoTaskMemFree(pidl);
    }
}

// -----------------------------------------------------------------------
// Reads UI state and launches the download thread
// -----------------------------------------------------------------------
void StartDownload(HWND hwnd) {
    // Determine which tab is active: 0 = Single, 1 = Playlist
    int tab = (int)SendDlgItemMessageA(hwnd, ID_TAB, TCM_GETCURSEL, 0, 0);
    bool playlist = (tab == 1);

    // Read URL from the correct tab's edit control
    char url[1024] = {};
    GetDlgItemTextA(playlist ? g_hTabPlaylist : g_hTabSingle, ID_URL_EDIT, url, sizeof(url));

    if (!strlen(url))     { SetDlgItemTextA(hwnd, ID_STATUS_LABEL, "Please enter a URL."); return; }
    if (g_folder.empty()) { SetDlgItemTextA(hwnd, ID_STATUS_LABEL, "Please select a folder."); return; }

    // Read format and quality from the shared controls on the main window
    bool mp3  = IsDlgButtonChecked(hwnd, ID_RADIO_MP3) == BST_CHECKED;
    int  qIdx = (int)SendDlgItemMessageA(hwnd, ID_QUALITY_COMBO, CB_GETCURSEL, 0, 0);

    // Map combobox index to yt-dlp format selector
    const char* qualities[] = {
        "bestvideo+bestaudio",
        "bestvideo[height<=1080]+bestaudio",
        "bestvideo[height<=720]+bestaudio",
        "bestvideo[height<=480]+bestaudio",
        "bestvideo[height<=360]+bestaudio",
    };
    std::string quality = (qIdx >= 0 && qIdx < 5) ? qualities[qIdx] : qualities[0];

    EnableWindow(GetDlgItem(hwnd, ID_DOWNLOAD_BTN), FALSE);
    SetDlgItemTextA(hwnd, ID_STATUS_LABEL,
        playlist
            ? (mp3 ? "Downloading playlist as MP3..." : "Downloading playlist...")
            : (mp3 ? "Downloading MP3..."             : "Downloading video..."));

    // Start the animated progress bar
    g_animating = true;
    g_animPos   = 0;
    ShowWindow(g_hProgress, SW_SHOW);
    SetTimer(hwnd, TIMER_ANIM, 30, NULL);

    CreateThread(NULL, 0, DownloadThread, new DownloadArgs{url, g_folder, quality, mp3, playlist}, 0, NULL);
}

// -----------------------------------------------------------------------
// Minimal window procedure for each tab page panel
// -----------------------------------------------------------------------
LRESULT CALLBACK TabPageProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// -----------------------------------------------------------------------
// Shows the panel for the selected tab and hides the other
// -----------------------------------------------------------------------
void SwitchTab(int index) {
    ShowWindow(g_hTabSingle,   index == 0 ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hTabPlaylist, index == 1 ? SW_SHOW : SW_HIDE);
}

// -----------------------------------------------------------------------
// Main window procedure
// -----------------------------------------------------------------------
LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {

    case WM_CREATE: {
        HINSTANCE hInst = ((LPCREATESTRUCT)lp)->hInstance;

        // Initialize Common Controls for the tab control
        INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_TAB_CLASSES };
        InitCommonControlsEx(&icc);

        // --- Tab control: full width with 10px margins ---
        HWND hTab = CreateWindowA(WC_TABCONTROLA, "",
            WS_CHILD | WS_VISIBLE,
            10, 5, 480, 65, hwnd, (HMENU)ID_TAB, hInst, NULL);

        // Insert "Single Video" tab
        TCITEMA ti = {}; ti.mask = TCIF_TEXT;
        ti.pszText = (LPSTR)"Single Video";
        SendMessageA(hTab, TCM_INSERTITEM, 0, (LPARAM)&ti);
        // Insert "Playlist" tab
        ti.pszText = (LPSTR)"Playlist";
        SendMessageA(hTab, TCM_INSERTITEM, 1, (LPARAM)&ti);

        // --- Single Video tab page ---
        g_hTabSingle = CreateWindowA("TabPage", NULL,
            WS_CHILD | WS_VISIBLE, 4, 24, 472, 34, hTab, NULL, hInst, NULL);
        CreateWindowA("STATIC", "URL:", WS_CHILD|WS_VISIBLE, 4, 7, 30, 20, g_hTabSingle, NULL, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,
            36, 5, 432, 22, g_hTabSingle, (HMENU)ID_URL_EDIT, NULL, NULL);

        // --- Playlist tab page ---
        g_hTabPlaylist = CreateWindowA("TabPage", NULL,
            WS_CHILD, 4, 24, 472, 34, hTab, NULL, hInst, NULL);
        CreateWindowA("STATIC", "URL:", WS_CHILD|WS_VISIBLE, 4, 7, 30, 20, g_hTabPlaylist, NULL, NULL, NULL);
        CreateWindowA("EDIT", "", WS_CHILD|WS_VISIBLE|WS_BORDER|ES_AUTOHSCROLL,
            36, 5, 432, 22, g_hTabPlaylist, (HMENU)ID_URL_EDIT, NULL, NULL);

        // --- Shared controls below the tab ---

        // Row: Save to label | folder path | Browse button
        CreateWindowA("STATIC", "Save to:", WS_CHILD|WS_VISIBLE, 10, 80, 55, 20, hwnd, NULL, NULL, NULL);
        CreateWindowA("STATIC", "(no folder selected)", WS_CHILD|WS_VISIBLE|SS_PATHELLIPSIS,
            68, 80, 310, 20, hwnd, (HMENU)ID_FOLDER_LABEL, NULL, NULL);
        CreateWindowA("BUTTON", "Browse", WS_CHILD|WS_VISIBLE,
            385, 77, 75, 24, hwnd, (HMENU)ID_BROWSE_BTN, NULL, NULL);

        // Row: Video radio | MP3 radio | Quality combo | Download button
        CreateWindowA("BUTTON", "Video", WS_CHILD|WS_VISIBLE|BS_AUTORADIOBUTTON|WS_GROUP,
            10, 112, 55, 22, hwnd, (HMENU)ID_RADIO_VIDEO, NULL, NULL);
        CreateWindowA("BUTTON", "MP3", WS_CHILD|WS_VISIBLE|BS_AUTORADIOBUTTON,
            70, 112, 50, 22, hwnd, (HMENU)ID_RADIO_MP3, NULL, NULL);
        CheckDlgButton(hwnd, ID_RADIO_VIDEO, BST_CHECKED);

        // Quality combobox
        HWND hCombo = CreateWindowA("COMBOBOX", NULL,
            WS_CHILD|WS_VISIBLE|CBS_DROPDOWNLIST|WS_VSCROLL,
            125, 111, 90, 120, hwnd, (HMENU)ID_QUALITY_COMBO, hInst, NULL);
        SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"Best");
        SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"1080p");
        SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"720p");
        SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"480p");
        SendMessageA(hCombo, CB_ADDSTRING, 0, (LPARAM)"360p");
        SendMessageA(hCombo, CB_SETCURSEL, 0, 0);

        // Download button — right-aligned
        CreateWindowA("BUTTON", "Download", WS_CHILD|WS_VISIBLE,
            385, 109, 75, 28, hwnd, (HMENU)ID_DOWNLOAD_BTN, NULL, NULL);

        // Progress bar
        g_hProgress = CreateWindowA("CustomProgress", NULL,
            WS_CHILD, 10, 148, 480, 14, hwnd, NULL, hInst, NULL);

        // Status label
        CreateWindowA("STATIC", "", WS_CHILD|WS_VISIBLE,
            10, 166, 480, 20, hwnd, (HMENU)ID_STATUS_LABEL, NULL, NULL);
        break;
    }

    case WM_NOTIFY: {
        // Check if the notification is from the tab control
        NMHDR* nmhdr = (NMHDR*)lp;
        if (nmhdr->idFrom == ID_TAB && nmhdr->code == TCN_SELCHANGE) {
            // Switch the visible tab page when the user clicks a tab
            int sel = (int)SendDlgItemMessageA(hwnd, ID_TAB, TCM_GETCURSEL, 0, 0);
            SwitchTab(sel);
        }
        break;
    }

    case WM_TIMER:
        if (wp == TIMER_ANIM) {
            g_animPos += 8;
            InvalidateRect(g_hProgress, NULL, FALSE);
        }
        break;

    case WM_COMMAND:
        if (LOWORD(wp) == ID_BROWSE_BTN)   BrowseFolder(hwnd);
        if (LOWORD(wp) == ID_DOWNLOAD_BTN) StartDownload(hwnd);
        // Show quality combobox when Video is selected
        if (LOWORD(wp) == ID_RADIO_VIDEO)  ShowWindow(GetDlgItem(hwnd, ID_QUALITY_COMBO), SW_SHOW);
        // Hide quality combobox when MP3 is selected
        if (LOWORD(wp) == ID_RADIO_MP3)    ShowWindow(GetDlgItem(hwnd, ID_QUALITY_COMBO), SW_HIDE);
        break;

    case WM_DOWNLOAD_DONE:
        KillTimer(hwnd, TIMER_ANIM);
        g_animating = false;
        ShowWindow(g_hProgress, SW_HIDE);
        EnableWindow(GetDlgItem(hwnd, ID_DOWNLOAD_BTN), TRUE);
        SetDlgItemTextA(hwnd, ID_STATUS_LABEL,
            wp == 0 ? "Download complete!" :
            wp == 2 ? "Failed to run yt-dlp. Make sure it's in PATH." :
                      "Error: yt-dlp failed. Is it installed?");
        break;

    case WM_DESTROY:
        // Kill yt-dlp if it is still running
        if (g_hProcess) TerminateProcess(g_hProcess, 1);
        PostQuitMessage(0);
        break;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

// -----------------------------------------------------------------------
// Entry point
// -----------------------------------------------------------------------
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE, LPSTR, int nCmdShow) {
    CoInitialize(NULL);

    // Register the tab page panel class
    WNDCLASSA tp = {};
    tp.lpfnWndProc   = TabPageProc;
    tp.hInstance     = hInst;
    tp.lpszClassName = "TabPage";
    tp.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1); // Match tab control background
    RegisterClassA(&tp);

    // Register the custom progress bar class
    WNDCLASSA pc = {};
    pc.lpfnWndProc   = ProgressProc;
    pc.hInstance     = hInst;
    pc.lpszClassName = "CustomProgress";
    pc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    RegisterClassA(&pc);

    // Register the main window class
    WNDCLASSA wc = {};
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.lpszClassName = "YTDownloader";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    RegisterClassA(&wc);

    // Calculate the correct total window size from the desired client area (500x195)
    // AdjustWindowRect accounts for title bar and borders so controls are never clipped
    RECT wr = { 0, 0, 500, 195 };
    AdjustWindowRect(&wr, WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX, FALSE);

    g_hwnd = CreateWindowA("YTDownloader", "YouTube Downloader",
        WS_OVERLAPPED|WS_CAPTION|WS_SYSMENU|WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, wr.right - wr.left, wr.bottom - wr.top, NULL, NULL, hInst, NULL);

    ShowWindow(g_hwnd, nCmdShow);
    UpdateWindow(g_hwnd);

    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }

    CoUninitialize();
    return 0;
}
