#include <windows.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>
#include "resource.h"
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <algorithm>
#include <filesystem>

namespace
{
constexpr wchar_t kMainWindowClass[] = L"ReminderAppMainWindow";
constexpr wchar_t kOverlayWindowClass[] = L"ReminderAppOverlayWindow";
constexpr UINT kTrayIconId = 1;
constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT_PTR kMinuteCheckTimerId = 1001;
constexpr UINT_PTR kOverlayAnimationTimerId = 2001;
constexpr UINT kCheckIntervalMs = 1000;
constexpr DWORD kAnimationDurationMs = 6000;
constexpr DWORD kAnimationCycleMs = 2000;

constexpr UINT IDM_TRAY_TEST = 40001;
constexpr UINT IDM_TRAY_RELOAD = 40002;
constexpr UINT IDM_TRAY_OPEN_CONFIG = 40003;
constexpr UINT IDM_TRAY_EXIT = 40004;

struct ReminderConfig
{
    int intervalMinutes = 15;
    std::wstring message = L"\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b";
};

struct OverlayWindowData
{
    std::wstring message;
};

struct AppState
{
    HINSTANCE instance = nullptr;
    HWND mainWindow = nullptr;
    HICON appIcon = nullptr;
    std::vector<HWND> overlays;
    ReminderConfig config;
    std::wstring exeDir;
    std::wstring configPath;
    std::wstring lastTriggeredMinute;
    DWORD animationStartTick = 0;
    bool isShowingReminder = false;
} g_app;

std::wstring Trim(const std::wstring& value)
{
    const auto first = value.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos)
    {
        return L"";
    }
    const auto last = value.find_last_not_of(L" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::wstring Utf8ToWide(const std::string& text)
{
    if (text.empty())
    {
        return L"";
    }

    const int required = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0);
    if (required <= 0)
    {
        return L"";
    }

    std::wstring wide(required, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), wide.data(), required);
    return wide;
}

std::string WideToUtf8(const std::wstring& text)
{
    if (text.empty())
    {
        return "";
    }

    const int required = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    if (required <= 0)
    {
        return "";
    }

    std::string utf8(required, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), utf8.data(), required, nullptr, nullptr);
    return utf8;
}

std::wstring GetDirectoryFromPath(const std::wstring& path)
{
    const auto separator = path.find_last_of(L"\\/");
    if (separator == std::wstring::npos)
    {
        return L".";
    }
    return path.substr(0, separator);
}

std::wstring GetExeDirectory()
{
    std::wstring buffer(MAX_PATH, L'\0');
    DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    while (length == buffer.size())
    {
        buffer.resize(buffer.size() * 2);
        length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
    }
    buffer.resize(length);
    return GetDirectoryFromPath(buffer);
}

void WriteDefaultConfigFile(const std::wstring& path)
{
    const char utf8Bom[] = { char(0xEF), char(0xBB), char(0xBF) };
    const std::wstring content =
        L"[schedule]\n"
        L"interval_minutes=15\n"
        L"\n"
        L"[display]\n"
        L"message=\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b\\n\u6d3b\u52a8\u80a9\u9888\uff0c\u559d\u70b9\u6c34\uff0c\u770b\u5411\u8fdc\u5904\n";

    std::ofstream file(std::filesystem::path(path), std::ios::binary);
    file.write(utf8Bom, sizeof(utf8Bom));
    const auto utf8 = WideToUtf8(content);
    file.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
}

ReminderConfig LoadConfigFile(const std::wstring& path)
{
    std::ifstream file(std::filesystem::path(path), std::ios::binary);
    if (!file)
    {
        WriteDefaultConfigFile(path);
        file.clear();
        file.open(std::filesystem::path(path), std::ios::binary);
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string raw = buffer.str();
    if (raw.size() >= 3 && static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB && static_cast<unsigned char>(raw[2]) == 0xBF)
    {
        raw.erase(0, 3);
    }

    ReminderConfig config;
    std::wstring section;
    std::wistringstream stream(Utf8ToWide(raw));
    std::wstring line;
    while (std::getline(stream, line))
    {
        line = Trim(line);
        if (line.empty() || line[0] == L';' || line[0] == L'#')
        {
            continue;
        }

        if (line.front() == L'[' && line.back() == L']')
        {
            section = Trim(line.substr(1, line.size() - 2));
            continue;
        }

        const auto equals = line.find(L'=');
        if (equals == std::wstring::npos)
        {
            continue;
        }

        const std::wstring key = Trim(line.substr(0, equals));
        const std::wstring value = Trim(line.substr(equals + 1));

        if (section == L"schedule" && key == L"interval_minutes")
        {
            try
            {
                const int parsed = std::stoi(value);
                if (parsed > 0 && parsed <= 1440)
                {
                    config.intervalMinutes = parsed;
                }
            }
            catch (...)
            {
            }
        }
        else if (section == L"display" && key == L"message")
        {
            config.message = value;
            size_t pos = 0;
            while ((pos = config.message.find(L"\\n", pos)) != std::wstring::npos)
            {
                config.message.replace(pos, 2, L"\n");
                ++pos;
            }
        }
    }

    config.intervalMinutes = std::clamp(config.intervalMinutes, 1, 1440);
    if (config.message.empty())
    {
        config.message = L"\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b";
    }
    return config;
}

void ReloadConfig()
{
    g_app.config = LoadConfigFile(g_app.configPath);
}

void ShowConfigOpenError()
{
    MessageBoxW(
        g_app.mainWindow,
        L"\u65e0\u6cd5\u6253\u5f00 settings.ini\uff0c\u8bf7\u624b\u52a8\u5230\u7a0b\u5e8f\u76ee\u5f55\u67e5\u770b\u3002",
        L"ReminderApp",
        MB_OK | MB_ICONWARNING);
}

void OpenConfigFile()
{
    const HINSTANCE result = ShellExecuteW(g_app.mainWindow, L"open", g_app.configPath.c_str(), nullptr, g_app.exeDir.c_str(), SW_SHOWNORMAL);
    if (reinterpret_cast<INT_PTR>(result) <= 32)
    {
        ShowConfigOpenError();
    }
}

void RemoveTrayIcon()
{
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_app.mainWindow;
    nid.uID = kTrayIconId;
    Shell_NotifyIconW(NIM_DELETE, &nid);
}

void UpdateOverlayAlpha(BYTE alpha)
{
    for (HWND overlay : g_app.overlays)
    {
        SetLayeredWindowAttributes(overlay, 0, alpha, LWA_ALPHA);
    }
}

void DestroyOverlayWindows()
{
    for (HWND overlay : g_app.overlays)
    {
        DestroyWindow(overlay);
    }
    g_app.overlays.clear();
    g_app.isShowingReminder = false;
    KillTimer(g_app.mainWindow, kOverlayAnimationTimerId);
}

LRESULT CALLBACK OverlayWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_NCCREATE:
    {
        auto* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return TRUE;
    }
    case WM_NCHITTEST:
        return HTTRANSPARENT;
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rect{};
        GetClientRect(hwnd, &rect);

        TRIVERTEX vertices[2]{};
        vertices[0].x = 0;
        vertices[0].y = 0;
        vertices[0].Red = 0x3C00;
        vertices[0].Green = 0xA900;
        vertices[0].Blue = 0x5E00;
        vertices[0].Alpha = 0x0000;
        vertices[1].x = rect.right;
        vertices[1].y = rect.bottom;
        vertices[1].Red = 0x1200;
        vertices[1].Green = 0x4B00;
        vertices[1].Blue = 0x2A00;
        vertices[1].Alpha = 0x0000;
        GRADIENT_RECT gradientRect{ 0, 1 };
        GradientFill(hdc, vertices, 2, &gradientRect, 1, GRADIENT_FILL_RECT_V);

        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, RGB(255, 248, 240));

        const int height = rect.bottom - rect.top;
        const int fontSize = std::max(44, height / 10);
        HFONT font = CreateFontW(
            fontSize, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
            VARIABLE_PITCH, L"Microsoft YaHei UI");
        HFONT oldFont = static_cast<HFONT>(SelectObject(hdc, font));

        auto* data = reinterpret_cast<OverlayWindowData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        std::wstring message = data ? data->message : L"\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b";

        RECT textRect{
            rect.left + (rect.right - rect.left) / 10,
            rect.top + (rect.bottom - rect.top) / 4,
            rect.right - (rect.right - rect.left) / 10,
            rect.bottom - (rect.bottom - rect.top) / 4
        };

        DrawTextW(hdc, message.c_str(), -1, &textRect, DT_CENTER | DT_VCENTER | DT_WORDBREAK);

        SelectObject(hdc, oldFont);
        DeleteObject(font);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_NCDESTROY:
    {
        auto* data = reinterpret_cast<OverlayWindowData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        delete data;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        return 0;
    }
    default:
        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
}

BOOL CALLBACK CreateOverlayForMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM)
{
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
    {
        return TRUE;
    }

    RECT rect = info.rcMonitor;
    auto* data = new OverlayWindowData{ g_app.config.message };

    HWND overlay = CreateWindowExW(
        WS_EX_TOPMOST | WS_EX_LAYERED | WS_EX_TOOLWINDOW,
        kOverlayWindowClass,
        L"Reminder Overlay",
        WS_POPUP,
        rect.left,
        rect.top,
        rect.right - rect.left,
        rect.bottom - rect.top,
        nullptr,
        nullptr,
        g_app.instance,
        data);

    if (!overlay)
    {
        delete data;
        return TRUE;
    }

    SetLayeredWindowAttributes(overlay, 0, 0, LWA_ALPHA);
    ShowWindow(overlay, SW_SHOW);
    UpdateWindow(overlay);
    g_app.overlays.push_back(overlay);
    return TRUE;
}

void ShowReminderNow()
{
    if (g_app.isShowingReminder)
    {
        g_app.animationStartTick = GetTickCount();
        return;
    }

    g_app.overlays.clear();
    EnumDisplayMonitors(nullptr, nullptr, CreateOverlayForMonitor, 0);
    if (g_app.overlays.empty())
    {
        MessageBoxW(g_app.mainWindow, L"\u672a\u627e\u5230\u53ef\u7528\u663e\u793a\u5668\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return;
    }

    g_app.isShowingReminder = true;
    g_app.animationStartTick = GetTickCount();
    SetTimer(g_app.mainWindow, kOverlayAnimationTimerId, 16, nullptr);
}

std::wstring GetCurrentTriggerKey(const SYSTEMTIME& now)
{
    wchar_t buffer[18]{};
    swprintf_s(buffer, L"%04u-%02u-%02u %02u:%02u", now.wYear, now.wMonth, now.wDay, now.wHour, now.wMinute);
    return buffer;
}

void HandleScheduleTick()
{
    SYSTEMTIME now{};
    GetLocalTime(&now);

    const std::wstring triggerKey = GetCurrentTriggerKey(now);
    const int totalMinutes = static_cast<int>(now.wHour) * 60 + static_cast<int>(now.wMinute);
    if (totalMinutes % g_app.config.intervalMinutes != 0)
    {
        return;
    }

    if (g_app.lastTriggeredMinute == triggerKey)
    {
        return;
    }

    g_app.lastTriggeredMinute = triggerKey;
    ShowReminderNow();
}

void UpdateAnimation()
{
    const DWORD elapsed = GetTickCount() - g_app.animationStartTick;
    if (elapsed >= kAnimationDurationMs)
    {
        DestroyOverlayWindows();
        return;
    }

    const DWORD cycleElapsed = elapsed % kAnimationCycleMs;
    double progress = static_cast<double>(cycleElapsed) / static_cast<double>(kAnimationCycleMs);
    double triangle = progress < 0.5 ? (progress * 2.0) : ((1.0 - progress) * 2.0);
    BYTE alpha = static_cast<BYTE>(40 + triangle * 215);
    UpdateOverlayAlpha(alpha);
}

void AddTrayIcon()
{
    NOTIFYICONDATAW nid{};
    nid.cbSize = sizeof(nid);
    nid.hWnd = g_app.mainWindow;
    nid.uID = kTrayIconId;
    nid.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid.uCallbackMessage = WM_TRAYICON;
    nid.hIcon = g_app.appIcon;
    wcscpy_s(nid.szTip, L"ReminderApp");
    Shell_NotifyIconW(NIM_ADD, &nid);
}

void ShowTrayMenu()
{
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, IDM_TRAY_TEST, L"\u7acb\u5373\u6d4b\u8bd5\u63d0\u9192");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_RELOAD, L"\u91cd\u65b0\u52a0\u8f7d\u914d\u7f6e");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_OPEN_CONFIG, L"\u6253\u5f00 settings.ini");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TRAY_EXIT, L"\u9000\u51fa");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(g_app.mainWindow);
    TrackPopupMenu(menu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, g_app.mainWindow, nullptr);
    DestroyMenu(menu);
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        g_app.mainWindow = hwnd;
        AddTrayIcon();
        SetTimer(hwnd, kMinuteCheckTimerId, kCheckIntervalMs, nullptr);
        return 0;
    case WM_TIMER:
        if (wParam == kMinuteCheckTimerId)
        {
            HandleScheduleTick();
        }
        else if (wParam == kOverlayAnimationTimerId)
        {
            UpdateAnimation();
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDM_TRAY_TEST:
            ShowReminderNow();
            return 0;
        case IDM_TRAY_RELOAD:
            ReloadConfig();
            MessageBoxW(hwnd, L"\u914d\u7f6e\u5df2\u91cd\u65b0\u52a0\u8f7d\u3002", L"ReminderApp", MB_OK | MB_ICONINFORMATION);
            return 0;
        case IDM_TRAY_OPEN_CONFIG:
            OpenConfigFile();
            return 0;
        case IDM_TRAY_EXIT:
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
        }
        break;
    case WM_TRAYICON:
        if (lParam == WM_RBUTTONUP || lParam == WM_CONTEXTMENU)
        {
            ShowTrayMenu();
        }
        else if (lParam == WM_LBUTTONDBLCLK)
        {
            ShowReminderNow();
        }
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, kMinuteCheckTimerId);
        DestroyOverlayWindows();
        RemoveTrayIcon();
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

ATOM RegisterWindowClasses(HINSTANCE instance)
{
    WNDCLASSEXW mainClass{};
    mainClass.cbSize = sizeof(mainClass);
    mainClass.lpfnWndProc = MainWndProc;
    mainClass.hInstance = instance;
    mainClass.lpszClassName = kMainWindowClass;
    mainClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    mainClass.hIcon = g_app.appIcon;
    mainClass.hIconSm = g_app.appIcon;
    const ATOM mainAtom = RegisterClassExW(&mainClass);

    WNDCLASSEXW overlayClass{};
    overlayClass.cbSize = sizeof(overlayClass);
    overlayClass.lpfnWndProc = OverlayWndProc;
    overlayClass.hInstance = instance;
    overlayClass.lpszClassName = kOverlayWindowClass;
    overlayClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    overlayClass.hIcon = g_app.appIcon;
    overlayClass.hIconSm = g_app.appIcon;
    overlayClass.hbrBackground = reinterpret_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    const ATOM overlayAtom = RegisterClassExW(&overlayClass);
    return (mainAtom != 0 && overlayAtom != 0) ? overlayAtom : 0;
}
}

int APIENTRY wWinMain(HINSTANCE instance, HINSTANCE, LPWSTR, int)
{
    SetProcessDpiAwareness(PROCESS_PER_MONITOR_DPI_AWARE);

    g_app.instance = instance;
    g_app.appIcon = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP_ICON), IMAGE_ICON, 0, 0, LR_DEFAULTSIZE));
    if (!g_app.appIcon)
    {
        g_app.appIcon = LoadIconW(nullptr, IDI_INFORMATION);
    }
    g_app.exeDir = GetExeDirectory();
    g_app.configPath = g_app.exeDir + L"\\settings.ini";
    ReloadConfig();

    if (!RegisterWindowClasses(instance))
    {
        MessageBoxW(nullptr, L"\u7a97\u53e3\u7c7b\u6ce8\u518c\u5931\u8d25\u3002", L"ReminderApp", MB_OK | MB_ICONERROR);
        return 1;
    }

    HWND hwnd = CreateWindowExW(
        0,
        kMainWindowClass,
        L"ReminderApp",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        640,
        480,
        nullptr,
        nullptr,
        instance,
        nullptr);

    if (!hwnd)
    {
        MessageBoxW(nullptr, L"\u4e3b\u7a97\u53e3\u521b\u5efa\u5931\u8d25\u3002", L"ReminderApp", MB_OK | MB_ICONERROR);
        return 1;
    }

    ShowWindow(hwnd, SW_HIDE);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0))
    {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    return static_cast<int>(msg.wParam);
}
