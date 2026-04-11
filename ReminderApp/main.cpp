#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>
#include "resource.h"
#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace
{
constexpr wchar_t kMainWindowClass[] = L"ReminderAppMainWindow";
constexpr wchar_t kOverlayWindowClass[] = L"ReminderAppOverlayWindow";
constexpr wchar_t kSettingsWindowClass[] = L"ReminderAppSettingsWindow";

constexpr UINT kTrayIconId = 1;
constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT_PTR kScheduleTimerId = 1001;
constexpr UINT_PTR kOverlayAnimationTimerId = 2001;
constexpr UINT_PTR kDismissWaitTimerId = 2002;
constexpr UINT kCheckIntervalMs = 1000;

constexpr UINT IDM_TRAY_SETTINGS = 40001;
constexpr UINT IDM_TRAY_TEST = 40002;
constexpr UINT IDM_TRAY_EXIT = 40003;

constexpr int IDC_INTERVAL_EDIT = 50001;
constexpr int IDC_DURATION_EDIT = 50002;
constexpr int IDC_CYCLES_EDIT = 50003;
constexpr int IDC_HOLD_EDIT = 50004;
constexpr int IDC_MESSAGE_EDIT = 50005;
constexpr int IDC_TOP_COLOR_BUTTON = 50006;
constexpr int IDC_BOTTOM_COLOR_BUTTON = 50007;
constexpr int IDC_TOP_COLOR_PREVIEW = 50008;
constexpr int IDC_BOTTOM_COLOR_PREVIEW = 50009;
constexpr int IDC_SAVE_BUTTON = 50010;
constexpr int IDC_CANCEL_BUTTON = 50011;
constexpr int IDC_TEST_BUTTON = 50012;
constexpr int IDC_PRESET_GREEN = 50013;
constexpr int IDC_PRESET_BLUE = 50014;
constexpr int IDC_PRESET_WARM = 50015;
constexpr int IDC_PRESET_DARK = 50016;

struct ReminderConfig
{
    int intervalMinutes = 15;
    int animationDurationMs = 6000;
    int fadeCycles = 3;
    int peakHoldMs = 350;
    COLORREF gradientTop = RGB(60, 169, 94);
    COLORREF gradientBottom = RGB(18, 75, 42);
    std::wstring message = L"\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b\n\u6d3b\u52a8\u80a9\u9888\uff0c\u559d\u70b9\u6c34\uff0c\u770b\u5411\u8fdc\u5904";
};

struct OverlayWindowData
{
    std::wstring message;
    COLORREF gradientTop;
    COLORREF gradientBottom;
};

struct SettingsWindowState
{
    ReminderConfig editingConfig;
};

struct AppState
{
    HINSTANCE instance = nullptr;
    HWND mainWindow = nullptr;
    HWND settingsWindow = nullptr;
    HICON appIcon = nullptr;
    std::vector<HWND> overlays;
    ReminderConfig config;
    std::wstring exeDir;
    std::wstring configPath;
    DWORD animationStartTick = 0;
    ULONGLONG scheduleStartTick = 0;
    long long lastTriggeredSlot = -1;
    bool isShowingReminder = false;
    bool waitingDismissInput = false;
    POINT dismissStartCursor{};
    bool dismissStartKeyDown[256]{};
    COLORREF customColors[16]{};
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

std::wstring EscapeMessage(const std::wstring& value)
{
    std::wstring escaped;
    escaped.reserve(value.size() + 8);
    for (wchar_t ch : value)
    {
        if (ch == L'\r')
        {
            continue;
        }
        if (ch == L'\n')
        {
            escaped += L"\\n";
        }
        else
        {
            escaped += ch;
        }
    }
    return escaped;
}

std::wstring UnescapeMessage(std::wstring value)
{
    size_t pos = 0;
    while ((pos = value.find(L"\\n", pos)) != std::wstring::npos)
    {
        value.replace(pos, 2, L"\n");
        ++pos;
    }
    return value;
}

std::wstring ColorToHex(COLORREF color)
{
    wchar_t buffer[8]{};
    swprintf_s(buffer, L"#%02X%02X%02X", GetRValue(color), GetGValue(color), GetBValue(color));
    return buffer;
}

bool ParseColor(const std::wstring& value, COLORREF& color)
{
    std::wstring trimmed = Trim(value);
    if (trimmed.size() != 7 || trimmed.front() != L'#')
    {
        return false;
    }

    wchar_t* end = nullptr;
    const long rgb = wcstol(trimmed.c_str() + 1, &end, 16);
    if (end != trimmed.c_str() + 7)
    {
        return false;
    }

    color = RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
    return true;
}

void WriteDefaultConfigFile(const std::wstring& path)
{
    const char utf8Bom[] = { char(0xEF), char(0xBB), char(0xBF) };
    const std::wstring content =
        L"[schedule]\n"
        L"interval_minutes=15\n"
        L"\n"
        L"[animation]\n"
        L"duration_ms=6000\n"
        L"fade_cycles=3\n"
        L"peak_hold_ms=350\n"
        L"\n"
        L"[display]\n"
        L"top_color=#3CA95E\n"
        L"bottom_color=#124B2A\n"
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

    ReminderConfig config;
    if (!file)
    {
        return config;
    }

    std::stringstream buffer;
    buffer << file.rdbuf();
    std::string raw = buffer.str();
    if (raw.size() >= 3 &&
        static_cast<unsigned char>(raw[0]) == 0xEF &&
        static_cast<unsigned char>(raw[1]) == 0xBB &&
        static_cast<unsigned char>(raw[2]) == 0xBF)
    {
        raw.erase(0, 3);
    }

    std::wistringstream stream(Utf8ToWide(raw));
    std::wstring section;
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

        try
        {
            if (section == L"schedule" && key == L"interval_minutes")
            {
                config.intervalMinutes = std::stoi(value);
            }
            else if (section == L"animation" && key == L"duration_ms")
            {
                config.animationDurationMs = std::stoi(value);
            }
            else if (section == L"animation" && key == L"fade_cycles")
            {
                config.fadeCycles = std::stoi(value);
            }
            else if (section == L"animation" && key == L"peak_hold_ms")
            {
                config.peakHoldMs = std::stoi(value);
            }
            else if (section == L"display" && key == L"message")
            {
                config.message = UnescapeMessage(value);
            }
            else if (section == L"display" && key == L"top_color")
            {
                ParseColor(value, config.gradientTop);
            }
            else if (section == L"display" && key == L"bottom_color")
            {
                ParseColor(value, config.gradientBottom);
            }
        }
        catch (...)
        {
        }
    }

    config.intervalMinutes = std::clamp(config.intervalMinutes, 1, 1440);
    config.animationDurationMs = std::clamp(config.animationDurationMs, 1000, 60000);
    config.fadeCycles = std::clamp(config.fadeCycles, 1, 20);
    config.peakHoldMs = std::clamp(config.peakHoldMs, 0, 5000);
    if (config.message.empty())
    {
        config.message = L"\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b";
    }

    return config;
}

void SaveConfigFile(const std::wstring& path, const ReminderConfig& config)
{
    const char utf8Bom[] = { char(0xEF), char(0xBB), char(0xBF) };
    std::wostringstream content;
    content
        << L"[schedule]\n"
        << L"interval_minutes=" << config.intervalMinutes << L"\n\n"
        << L"[animation]\n"
        << L"duration_ms=" << config.animationDurationMs << L"\n"
        << L"fade_cycles=" << config.fadeCycles << L"\n"
        << L"peak_hold_ms=" << config.peakHoldMs << L"\n\n"
        << L"[display]\n"
        << L"top_color=" << ColorToHex(config.gradientTop) << L"\n"
        << L"bottom_color=" << ColorToHex(config.gradientBottom) << L"\n"
        << L"message=" << EscapeMessage(config.message) << L"\n";

    std::ofstream file(std::filesystem::path(path), std::ios::binary | std::ios::trunc);
    file.write(utf8Bom, sizeof(utf8Bom));
    const auto utf8 = WideToUtf8(content.str());
    file.write(utf8.data(), static_cast<std::streamsize>(utf8.size()));
}

void ResetScheduleAnchor()
{
    g_app.scheduleStartTick = GetTickCount64();
    g_app.lastTriggeredSlot = -1;
}

void LoadConfig()
{
    g_app.config = LoadConfigFile(g_app.configPath);
}

void SaveCurrentConfig()
{
    SaveConfigFile(g_app.configPath, g_app.config);
}

void DestroyOverlayWindows();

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

void CaptureDismissInputBaseline()
{
    GetCursorPos(&g_app.dismissStartCursor);
    for (int i = 0; i < 256; ++i)
    {
        g_app.dismissStartKeyDown[i] = (GetAsyncKeyState(i) & 0x8000) != 0;
    }
}

void BeginDismissWait()
{
    g_app.waitingDismissInput = true;
    KillTimer(g_app.mainWindow, kOverlayAnimationTimerId);
    UpdateOverlayAlpha(255);
    CaptureDismissInputBaseline();
    SetTimer(g_app.mainWindow, kDismissWaitTimerId, 40, nullptr);
}

void CheckDismissInput()
{
    if (!g_app.waitingDismissInput)
    {
        return;
    }

    POINT current{};
    GetCursorPos(&current);
    if (current.x != g_app.dismissStartCursor.x || current.y != g_app.dismissStartCursor.y)
    {
        DestroyOverlayWindows();
        return;
    }

    for (int i = 0; i < 256; ++i)
    {
        const bool keyDown = (GetAsyncKeyState(i) & 0x8000) != 0;
        if (keyDown && !g_app.dismissStartKeyDown[i])
        {
            DestroyOverlayWindows();
            return;
        }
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
    g_app.waitingDismissInput = false;
    KillTimer(g_app.mainWindow, kOverlayAnimationTimerId);
    KillTimer(g_app.mainWindow, kDismissWaitTimerId);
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
        auto* data = reinterpret_cast<OverlayWindowData*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        const COLORREF topColor = data ? data->gradientTop : g_app.config.gradientTop;
        const COLORREF bottomColor = data ? data->gradientBottom : g_app.config.gradientBottom;

        vertices[0].Red = static_cast<COLOR16>(GetRValue(topColor) << 8);
        vertices[0].Green = static_cast<COLOR16>(GetGValue(topColor) << 8);
        vertices[0].Blue = static_cast<COLOR16>(GetBValue(topColor) << 8);
        vertices[0].Alpha = 0x0000;
        vertices[1].x = rect.right;
        vertices[1].y = rect.bottom;
        vertices[1].Red = static_cast<COLOR16>(GetRValue(bottomColor) << 8);
        vertices[1].Green = static_cast<COLOR16>(GetGValue(bottomColor) << 8);
        vertices[1].Blue = static_cast<COLOR16>(GetBValue(bottomColor) << 8);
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

        const std::wstring message = data ? data->message : L"\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b";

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
    auto* data = new OverlayWindowData{ g_app.config.message, g_app.config.gradientTop, g_app.config.gradientBottom };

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
        g_app.waitingDismissInput = false;
        KillTimer(g_app.mainWindow, kDismissWaitTimerId);
        SetTimer(g_app.mainWindow, kOverlayAnimationTimerId, 16, nullptr);
        UpdateOverlayAlpha(40);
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
    g_app.waitingDismissInput = false;
    g_app.animationStartTick = GetTickCount();
    SetTimer(g_app.mainWindow, kOverlayAnimationTimerId, 16, nullptr);
}

void HandleScheduleTick()
{
    const ULONGLONG intervalMs = static_cast<ULONGLONG>(g_app.config.intervalMinutes) * 60ULL * 1000ULL;
    if (intervalMs == 0)
    {
        return;
    }

    const ULONGLONG elapsedMs = GetTickCount64() - g_app.scheduleStartTick;
    if (elapsedMs < intervalMs)
    {
        return;
    }

    const long long slot = static_cast<long long>(elapsedMs / intervalMs);
    if (slot <= g_app.lastTriggeredSlot)
    {
        return;
    }

    g_app.lastTriggeredSlot = slot;
    ShowReminderNow();
}

void UpdateAnimation()
{
    const int totalDuration = std::max(g_app.config.animationDurationMs, 1000);
    const int cycleCount = std::max(g_app.config.fadeCycles, 1);
    const int cycleDuration = std::max(totalDuration / cycleCount, 250);
    const int holdDuration = std::min(g_app.config.peakHoldMs, std::max(0, cycleDuration - 40));
    const int fadeDuration = std::max(20, (cycleDuration - holdDuration) / 2);

    const DWORD elapsed = GetTickCount() - g_app.animationStartTick;
    if (elapsed >= static_cast<DWORD>(totalDuration))
    {
        BeginDismissWait();
        return;
    }

    const DWORD cycleElapsed = elapsed % static_cast<DWORD>(cycleDuration);
    const DWORD cycleIndex = elapsed / static_cast<DWORD>(cycleDuration);
    const bool isLastCycle = cycleIndex >= static_cast<DWORD>(cycleCount - 1);

    BYTE alpha = 40;
    if (isLastCycle)
    {
        const DWORD lastCycleStart = static_cast<DWORD>(cycleCount - 1) * static_cast<DWORD>(cycleDuration);
        const DWORD lastElapsed = elapsed > lastCycleStart ? (elapsed - lastCycleStart) : 0;
        if (lastElapsed < static_cast<DWORD>(fadeDuration))
        {
            const double p = static_cast<double>(lastElapsed) / static_cast<double>(fadeDuration);
            alpha = static_cast<BYTE>(40 + p * 215);
        }
        else
        {
            alpha = 255;
        }
    }
    else if (cycleElapsed < static_cast<DWORD>(fadeDuration))
    {
        const double p = static_cast<double>(cycleElapsed) / static_cast<double>(fadeDuration);
        alpha = static_cast<BYTE>(40 + p * 215);
    }
    else if (cycleElapsed < static_cast<DWORD>(fadeDuration + holdDuration))
    {
        alpha = 255;
    }
    else
    {
        const DWORD fadeOutElapsed = cycleElapsed - static_cast<DWORD>(fadeDuration + holdDuration);
        const double raw = static_cast<double>(fadeOutElapsed) / static_cast<double>(fadeDuration);
        const double p = std::clamp(raw, 0.0, 1.0);
        alpha = static_cast<BYTE>(255 - p * 215);
    }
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
    AppendMenuW(menu, MF_STRING, IDM_TRAY_SETTINGS, L"\u6253\u5f00\u8bbe\u7f6e");
    AppendMenuW(menu, MF_STRING, IDM_TRAY_TEST, L"\u7acb\u5373\u6d4b\u8bd5\u63d0\u9192");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, IDM_TRAY_EXIT, L"\u9000\u51fa");

    POINT pt{};
    GetCursorPos(&pt);
    SetForegroundWindow(g_app.mainWindow);
    TrackPopupMenu(menu, TPM_BOTTOMALIGN | TPM_LEFTALIGN, pt.x, pt.y, 0, g_app.mainWindow, nullptr);
    DestroyMenu(menu);
}

void SetChildWindowFont(HWND parent, HFONT font)
{
    HWND child = GetWindow(parent, GW_CHILD);
    while (child)
    {
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
        child = GetWindow(child, GW_HWNDNEXT);
    }
}

void ApplyColorPreset(ReminderConfig& config, int presetId)
{
    switch (presetId)
    {
    case IDC_PRESET_GREEN:
        config.gradientTop = RGB(60, 169, 94);
        config.gradientBottom = RGB(18, 75, 42);
        break;
    case IDC_PRESET_BLUE:
        config.gradientTop = RGB(74, 145, 226);
        config.gradientBottom = RGB(27, 67, 120);
        break;
    case IDC_PRESET_WARM:
        config.gradientTop = RGB(233, 146, 80);
        config.gradientBottom = RGB(130, 70, 30);
        break;
    case IDC_PRESET_DARK:
        config.gradientTop = RGB(96, 103, 112);
        config.gradientBottom = RGB(35, 40, 47);
        break;
    default:
        break;
    }
}

void PopulateSettingsControls(HWND hwnd, const ReminderConfig& config)
{
    SetDlgItemInt(hwnd, IDC_INTERVAL_EDIT, config.intervalMinutes, FALSE);
    SetDlgItemInt(hwnd, IDC_DURATION_EDIT, config.animationDurationMs, FALSE);
    SetDlgItemInt(hwnd, IDC_CYCLES_EDIT, config.fadeCycles, FALSE);
    SetDlgItemInt(hwnd, IDC_HOLD_EDIT, config.peakHoldMs, FALSE);
    SetDlgItemTextW(hwnd, IDC_MESSAGE_EDIT, config.message.c_str());
    SetDlgItemTextW(hwnd, IDC_TOP_COLOR_BUTTON, ColorToHex(config.gradientTop).c_str());
    SetDlgItemTextW(hwnd, IDC_BOTTOM_COLOR_BUTTON, ColorToHex(config.gradientBottom).c_str());
    InvalidateRect(GetDlgItem(hwnd, IDC_TOP_COLOR_PREVIEW), nullptr, TRUE);
    InvalidateRect(GetDlgItem(hwnd, IDC_BOTTOM_COLOR_PREVIEW), nullptr, TRUE);
}

void CreateSettingsControls(HWND hwnd)
{
    constexpr DWORD labelStyle = WS_CHILD | WS_VISIBLE;
    constexpr DWORD editStyle = WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL;
    constexpr DWORD buttonStyle = WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON;
    constexpr DWORD previewStyle = WS_CHILD | WS_VISIBLE | SS_OWNERDRAW;

    CreateWindowW(L"STATIC", L"\u63d0\u9192\u95f4\u9694\uff08\u5206\u949f\uff0c\u4ece\u542f\u52a8\u540e\u5f00\u59cb\uff09", labelStyle, 20, 20, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 18, 120, 24, hwnd, reinterpret_cast<HMENU>(IDC_INTERVAL_EDIT), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u6e10\u53d8\u603b\u65f6\u95f4\uff08\u6beb\u79d2\uff09", labelStyle, 20, 58, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 56, 120, 24, hwnd, reinterpret_cast<HMENU>(IDC_DURATION_EDIT), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u6e10\u53d8\u6b21\u6570", labelStyle, 20, 96, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 94, 120, 24, hwnd, reinterpret_cast<HMENU>(IDC_CYCLES_EDIT), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u5cf0\u503c\u6301\u7eed\u65f6\u95f4\uff08\u6beb\u79d2\uff09", labelStyle, 20, 134, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 132, 120, 24, hwnd, reinterpret_cast<HMENU>(IDC_HOLD_EDIT), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u9876\u90e8\u989c\u8272", labelStyle, 20, 172, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"", buttonStyle, 130, 168, 110, 28, hwnd, reinterpret_cast<HMENU>(IDC_TOP_COLOR_BUTTON), g_app.instance, nullptr);
    CreateWindowW(L"STATIC", L"", previewStyle, 255, 168, 40, 28, hwnd, reinterpret_cast<HMENU>(IDC_TOP_COLOR_PREVIEW), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u5e95\u90e8\u989c\u8272", labelStyle, 20, 210, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"", buttonStyle, 130, 206, 110, 28, hwnd, reinterpret_cast<HMENU>(IDC_BOTTOM_COLOR_BUTTON), g_app.instance, nullptr);
    CreateWindowW(L"STATIC", L"", previewStyle, 255, 206, 40, 28, hwnd, reinterpret_cast<HMENU>(IDC_BOTTOM_COLOR_PREVIEW), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u63a8\u8350\u914d\u8272", labelStyle, 20, 248, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u62a4\u773c\u7eff", buttonStyle, 120, 244, 70, 28, hwnd, reinterpret_cast<HMENU>(IDC_PRESET_GREEN), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u6e05\u723d\u84dd", buttonStyle, 195, 244, 70, 28, hwnd, reinterpret_cast<HMENU>(IDC_PRESET_BLUE), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u6696\u6a59", buttonStyle, 270, 244, 55, 28, hwnd, reinterpret_cast<HMENU>(IDC_PRESET_WARM), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u6df1\u7070", buttonStyle, 330, 244, 55, 28, hwnd, reinterpret_cast<HMENU>(IDC_PRESET_DARK), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u63d0\u9192\u6587\u6848", labelStyle, 20, 282, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(
        L"EDIT",
        L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_LEFT | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL,
        20,
        308,
        370,
        95,
        hwnd,
        reinterpret_cast<HMENU>(IDC_MESSAGE_EDIT),
        g_app.instance,
        nullptr);

    CreateWindowW(L"BUTTON", L"\u4fdd\u5b58", buttonStyle, 20, 418, 90, 32, hwnd, reinterpret_cast<HMENU>(IDC_SAVE_BUTTON), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u53d6\u6d88", buttonStyle, 120, 418, 90, 32, hwnd, reinterpret_cast<HMENU>(IDC_CANCEL_BUTTON), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u7acb\u5373\u6d4b\u8bd5", buttonStyle, 300, 418, 90, 32, hwnd, reinterpret_cast<HMENU>(IDC_TEST_BUTTON), g_app.instance, nullptr);
}

bool ChooseConfigColor(HWND owner, COLORREF& color)
{
    CHOOSECOLORW chooseColor{};
    chooseColor.lStructSize = sizeof(chooseColor);
    chooseColor.hwndOwner = owner;
    chooseColor.rgbResult = color;
    chooseColor.lpCustColors = g_app.customColors;
    chooseColor.Flags = CC_FULLOPEN | CC_RGBINIT;
    if (!ChooseColorW(&chooseColor))
    {
        return false;
    }

    color = chooseColor.rgbResult;
    return true;
}

bool ReadSettingsFromControls(HWND hwnd, ReminderConfig& config)
{
    BOOL translated = FALSE;
    const UINT interval = GetDlgItemInt(hwnd, IDC_INTERVAL_EDIT, &translated, FALSE);
    if (!translated || interval < 1 || interval > 1440)
    {
        MessageBoxW(hwnd, L"\u63d0\u9192\u95f4\u9694\u9700\u8981\u5728 1 \u5230 1440 \u5206\u949f\u4e4b\u95f4\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    const UINT duration = GetDlgItemInt(hwnd, IDC_DURATION_EDIT, &translated, FALSE);
    if (!translated || duration < 1000 || duration > 60000)
    {
        MessageBoxW(hwnd, L"\u6e10\u53d8\u603b\u65f6\u95f4\u9700\u8981\u5728 1000 \u5230 60000 \u6beb\u79d2\u4e4b\u95f4\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    const UINT cycles = GetDlgItemInt(hwnd, IDC_CYCLES_EDIT, &translated, FALSE);
    if (!translated || cycles < 1 || cycles > 20)
    {
        MessageBoxW(hwnd, L"\u6e10\u53d8\u6b21\u6570\u9700\u8981\u5728 1 \u5230 20 \u4e4b\u95f4\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    const UINT holdMs = GetDlgItemInt(hwnd, IDC_HOLD_EDIT, &translated, FALSE);
    if (!translated || holdMs > 5000)
    {
        MessageBoxW(hwnd, L"\u5cf0\u503c\u6301\u7eed\u65f6\u95f4\u9700\u8981\u5728 0 \u5230 5000 \u6beb\u79d2\u4e4b\u95f4\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    std::wstring message(2048, L'\0');
    const int length = GetDlgItemTextW(hwnd, IDC_MESSAGE_EDIT, message.data(), static_cast<int>(message.size()));
    message.resize(std::max(length, 0));
    if (Trim(message).empty())
    {
        MessageBoxW(hwnd, L"\u63d0\u9192\u6587\u6848\u4e0d\u80fd\u4e3a\u7a7a\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    config.intervalMinutes = static_cast<int>(interval);
    config.animationDurationMs = static_cast<int>(duration);
    config.fadeCycles = static_cast<int>(cycles);
    config.peakHoldMs = static_cast<int>(holdMs);
    config.message = message;
    return true;
}

void ApplyConfigAndPersist(const ReminderConfig& config)
{
    g_app.config = config;
    SaveCurrentConfig();
    ResetScheduleAnchor();
}

void OpenSettingsWindow();

LRESULT CALLBACK SettingsWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_NCCREATE:
    {
        auto* state = new SettingsWindowState{ g_app.config };
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(state));
        return TRUE;
    }
    case WM_CREATE:
    {
        CreateSettingsControls(hwnd);
        PopulateSettingsControls(hwnd, g_app.config);
        HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        SetChildWindowFont(hwnd, font);
        return 0;
    }
    case WM_COMMAND:
    {
        auto* state = reinterpret_cast<SettingsWindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        switch (LOWORD(wParam))
        {
        case IDC_TOP_COLOR_BUTTON:
            if (ChooseConfigColor(hwnd, state->editingConfig.gradientTop))
            {
                SetDlgItemTextW(hwnd, IDC_TOP_COLOR_BUTTON, ColorToHex(state->editingConfig.gradientTop).c_str());
                InvalidateRect(GetDlgItem(hwnd, IDC_TOP_COLOR_PREVIEW), nullptr, TRUE);
            }
            return 0;
        case IDC_BOTTOM_COLOR_BUTTON:
            if (ChooseConfigColor(hwnd, state->editingConfig.gradientBottom))
            {
                SetDlgItemTextW(hwnd, IDC_BOTTOM_COLOR_BUTTON, ColorToHex(state->editingConfig.gradientBottom).c_str());
                InvalidateRect(GetDlgItem(hwnd, IDC_BOTTOM_COLOR_PREVIEW), nullptr, TRUE);
            }
            return 0;
        case IDC_PRESET_GREEN:
        case IDC_PRESET_BLUE:
        case IDC_PRESET_WARM:
        case IDC_PRESET_DARK:
            ApplyColorPreset(state->editingConfig, LOWORD(wParam));
            SetDlgItemTextW(hwnd, IDC_TOP_COLOR_BUTTON, ColorToHex(state->editingConfig.gradientTop).c_str());
            SetDlgItemTextW(hwnd, IDC_BOTTOM_COLOR_BUTTON, ColorToHex(state->editingConfig.gradientBottom).c_str());
            InvalidateRect(GetDlgItem(hwnd, IDC_TOP_COLOR_PREVIEW), nullptr, TRUE);
            InvalidateRect(GetDlgItem(hwnd, IDC_BOTTOM_COLOR_PREVIEW), nullptr, TRUE);
            return 0;
        case IDC_SAVE_BUTTON:
        {
            ReminderConfig updated = state->editingConfig;
            if (!ReadSettingsFromControls(hwnd, updated))
            {
                return 0;
            }

            state->editingConfig = updated;
            ApplyConfigAndPersist(updated);
            MessageBoxW(hwnd, L"\u8bbe\u7f6e\u5df2\u4fdd\u5b58\uff0c\u8ba1\u65f6\u5df2\u4ece\u73b0\u5728\u91cd\u65b0\u5f00\u59cb\u3002", L"ReminderApp", MB_OK | MB_ICONINFORMATION);
            DestroyWindow(hwnd);
            return 0;
        }
        case IDC_TEST_BUTTON:
        {
            ReminderConfig preview = state->editingConfig;
            if (!ReadSettingsFromControls(hwnd, preview))
            {
                return 0;
            }

            const ReminderConfig previous = g_app.config;
            g_app.config = preview;
            ShowReminderNow();
            g_app.config = previous;
            return 0;
        }
        case IDC_CANCEL_BUTTON:
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
        }
        break;
    }
    case WM_DRAWITEM:
    {
        auto* drawItem = reinterpret_cast<DRAWITEMSTRUCT*>(lParam);
        auto* state = reinterpret_cast<SettingsWindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (!state || (drawItem->CtlID != IDC_TOP_COLOR_PREVIEW && drawItem->CtlID != IDC_BOTTOM_COLOR_PREVIEW))
        {
            break;
        }

        const COLORREF color = (drawItem->CtlID == IDC_TOP_COLOR_PREVIEW)
            ? state->editingConfig.gradientTop
            : state->editingConfig.gradientBottom;

        HBRUSH brush = CreateSolidBrush(color);
        FillRect(drawItem->hDC, &drawItem->rcItem, brush);
        DeleteObject(brush);
        FrameRect(drawItem->hDC, &drawItem->rcItem, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        return TRUE;
    }
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
    {
        auto* state = reinterpret_cast<SettingsWindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        delete state;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        g_app.settingsWindow = nullptr;
        return 0;
    }
    default:
        break;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void OpenSettingsWindow()
{
    if (g_app.settingsWindow && IsWindow(g_app.settingsWindow))
    {
        ShowWindow(g_app.settingsWindow, SW_SHOWNORMAL);
        SetForegroundWindow(g_app.settingsWindow);
        return;
    }

    g_app.settingsWindow = CreateWindowExW(
        WS_EX_APPWINDOW,
        kSettingsWindowClass,
        L"ReminderApp \u8bbe\u7f6e",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT,
        CW_USEDEFAULT,
        430,
        560,
        nullptr,
        nullptr,
        g_app.instance,
        nullptr);

    if (g_app.settingsWindow)
    {
        ShowWindow(g_app.settingsWindow, SW_SHOWNORMAL);
        UpdateWindow(g_app.settingsWindow);
    }
}

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
        g_app.mainWindow = hwnd;
        AddTrayIcon();
        SetTimer(hwnd, kScheduleTimerId, kCheckIntervalMs, nullptr);
        return 0;
    case WM_TIMER:
        if (wParam == kScheduleTimerId)
        {
            HandleScheduleTick();
        }
        else if (wParam == kOverlayAnimationTimerId)
        {
            UpdateAnimation();
        }
        else if (wParam == kDismissWaitTimerId)
        {
            CheckDismissInput();
        }
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wParam))
        {
        case IDM_TRAY_SETTINGS:
            OpenSettingsWindow();
            return 0;
        case IDM_TRAY_TEST:
            ShowReminderNow();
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
            OpenSettingsWindow();
        }
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, kScheduleTimerId);
        DestroyOverlayWindows();
        RemoveTrayIcon();
        if (g_app.settingsWindow && IsWindow(g_app.settingsWindow))
        {
            DestroyWindow(g_app.settingsWindow);
        }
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

    WNDCLASSEXW settingsClass{};
    settingsClass.cbSize = sizeof(settingsClass);
    settingsClass.lpfnWndProc = SettingsWndProc;
    settingsClass.hInstance = instance;
    settingsClass.lpszClassName = kSettingsWindowClass;
    settingsClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    settingsClass.hIcon = g_app.appIcon;
    settingsClass.hIconSm = g_app.appIcon;
    settingsClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    const ATOM settingsAtom = RegisterClassExW(&settingsClass);

    return (mainAtom != 0 && overlayAtom != 0 && settingsAtom != 0) ? settingsAtom : 0;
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
    LoadConfig();
    ResetScheduleAnchor();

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
