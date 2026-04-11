#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>
#include "resource.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib, "Ws2_32.lib")
#pragma comment(lib, "Iphlpapi.lib")

namespace
{
constexpr wchar_t kMainWindowClass[] = L"ReminderAppMainWindow";
constexpr wchar_t kOverlayWindowClass[] = L"ReminderAppOverlayWindow";
constexpr wchar_t kSettingsWindowClass[] = L"ReminderAppSettingsWindow";
constexpr wchar_t kBroadcastWindowClass[] = L"ReminderAppBroadcastWindow";

constexpr UINT kTrayIconId = 1;
constexpr UINT WM_TRAYICON = WM_APP + 1;
constexpr UINT_PTR kScheduleTimerId = 1001;
constexpr UINT_PTR kBroadcastPollTimerId = 1002;
constexpr UINT_PTR kWorkTimeTimerId = 1003;
constexpr UINT_PTR kOverlayAnimationTimerId = 2001;
constexpr UINT_PTR kDismissWaitTimerId = 2002;
constexpr UINT kCheckIntervalMs = 1000;

constexpr UINT IDM_TRAY_SETTINGS = 40001;
constexpr UINT IDM_TRAY_TEST = 40002;
constexpr UINT IDM_TRAY_EXIT = 40003;
constexpr UINT IDM_TRAY_SEND_CODE_RED = 40004;

constexpr int IDC_INTERVAL_EDIT = 50001;
constexpr int IDC_DURATION_EDIT = 50002;
constexpr int IDC_CYCLES_EDIT = 50003;
constexpr int IDC_HOLD_EDIT = 50004;
constexpr int IDC_MESSAGE_EDIT = 50005;
constexpr int IDC_TOP_COLOR_BUTTON = 50006;
constexpr int IDC_BOTTOM_COLOR_BUTTON = 50007;
constexpr int IDC_TOP_COLOR_PREVIEW = 50008;
constexpr int IDC_BOTTOM_COLOR_PREVIEW = 50009;
constexpr int IDC_TEXT_COLOR_BUTTON = 50027;
constexpr int IDC_TEXT_COLOR_PREVIEW = 50028;
constexpr int IDC_SAVE_BUTTON = 50010;
constexpr int IDC_CANCEL_BUTTON = 50011;
constexpr int IDC_TEST_BUTTON = 50012;
constexpr int IDC_PRESET_GREEN = 50013;
constexpr int IDC_PRESET_BLUE = 50014;
constexpr int IDC_PRESET_WARM = 50015;
constexpr int IDC_PRESET_DARK = 50016;
constexpr int IDC_BROADCAST_BUTTON = 50017;
constexpr int IDC_ADAPTER_MODE_COMBO = 50018;
constexpr int IDC_ADAPTER_COMBO = 50019;
constexpr int IDC_CHINESE_FONT_COMBO = 50020;
constexpr int IDC_CODERED_FLASH_MS_EDIT = 50021;
constexpr int IDC_CODERED_FLASH_COUNT_EDIT = 50022;
constexpr int IDC_ENGLISH_FONT_COMBO = 50023;
constexpr int IDC_FONT_SIZE_EDIT = 50024;
constexpr int IDC_CODERED_MONITOR_COMBO = 50025;
constexpr int IDC_WORKTIME_LABEL = 50026;

constexpr u_short kBroadcastPort = 41041;
constexpr int kBroadcastPollMs = 150;
constexpr wchar_t kCodeRedMessage[] = L"Code Red";
constexpr COLORREF kCodeRedTop = RGB(190, 20, 20);
constexpr COLORREF kCodeRedBottom = RGB(80, 0, 0);
constexpr char kCodeRedPacket[] = "REMINDERAPP_CODE_RED_V1";

struct ReminderConfig
{
    int intervalMinutes = 15;
    int animationDurationMs = 6000;
    int fadeCycles = 3;
    int peakHoldMs = 350;
    int codeRedFlashCycleMs = 60;
    int codeRedFlashCount = 6;
    int fontSizePercent = 100;
    COLORREF gradientTop = RGB(60, 169, 94);
    COLORREF gradientBottom = RGB(18, 75, 42);
    COLORREF textColor = RGB(255, 255, 255);
    std::wstring chineseFontName = L"Microsoft YaHei";
    std::wstring englishFontName = L"Times New Roman";
    std::wstring message = L"\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b\n\u6d3b\u52a8\u80a9\u9888\uff0c\u559d\u70b9\u6c34\uff0c\u770b\u5411\u8fdc\u5904";
    std::wstring codeRedMonitorId;
    bool networkAutoSelect = true;
    std::wstring manualAdapterId;
};

struct OverlayWindowData
{
    std::wstring message;
    COLORREF gradientTop;
    COLORREF gradientBottom;
    COLORREF textColor;
    std::wstring chineseFontName;
    std::wstring englishFontName;
    int fontSizePercent;
};

struct ReminderVisual
{
    std::wstring message;
    COLORREF gradientTop = RGB(60, 169, 94);
    COLORREF gradientBottom = RGB(18, 75, 42);
    COLORREF textColor = RGB(255, 255, 255);
    std::wstring chineseFontName = L"Microsoft YaHei";
    std::wstring englishFontName = L"Times New Roman";
    int fontSizePercent = 100;
};

struct NetworkAdapterInfo
{
    std::wstring adapterId;
    std::wstring friendlyName;
    std::wstring description;
    DWORD ifIndex = 0;
    DWORD ifType = 0;
    bool isUp = false;
    bool isLoopback = false;
    bool likelyVirtual = false;
    bool hasGateway = false;
    in_addr ip{};
    in_addr mask{};
    in_addr gateway{};
    in_addr broadcast{};
    int score = 0;
};

struct DisplayMonitorInfo
{
    HMONITOR handle = nullptr;
    std::wstring deviceName;
    std::wstring displayName;
    RECT bounds{};
    bool isPrimary = false;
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
    HWND broadcastWindow = nullptr;
    HWND workTimeLabel = nullptr;
    HICON appIcon = nullptr;
    HFONT broadcastButtonFont = nullptr;
    HFONT workTimeFont = nullptr;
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
    ReminderVisual activeVisual;
    bool activeCodeRed = false;
    SOCKET broadcastSocket = INVALID_SOCKET;
    bool winsockReady = false;
    sockaddr_in broadcastAddress{};
    NetworkAdapterInfo selectedAdapter{};
    bool hasSelectedAdapter = false;
    std::vector<NetworkAdapterInfo> discoveredAdapters;
    std::vector<DisplayMonitorInfo> discoveredMonitors;
    ULONGLONG lastCodeRedTick = 0;
    bool hasInputBaseline = false;
    POINT inputBaselineCursor{};
    bool inputBaselineKeyDown[256]{};
    bool workTimeRunning = false;
    ULONGLONG workAccumulatedMs = 0;
    ULONGLONG workLastTick = 0;
    int workDayKey = 0;
    COLORREF customColors[16]{};
} g_app;

std::wstring ColorToHex(COLORREF color);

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

std::string SanitizeLogText(std::string text)
{
    for (char& ch : text)
    {
        if (ch == '\r' || ch == '\n')
        {
            ch = ' ';
        }
    }
    return text;
}

std::string SockaddrToString(const sockaddr_in& addr)
{
    char ip[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, const_cast<in_addr*>(&addr.sin_addr), ip, sizeof(ip));
    std::ostringstream os;
    os << ip << ":" << ntohs(addr.sin_port);
    return os.str();
}

void WriteLogLine(const std::string& message)
{
    (void)message;
}

void LogConfigSnapshot(const char* stage)
{
    std::ostringstream os;
    os
        << "CONFIG[" << stage << "] "
        << "path=" << SanitizeLogText(WideToUtf8(g_app.configPath))
        << " exists=" << (std::filesystem::exists(std::filesystem::path(g_app.configPath)) ? "1" : "0");
    if (std::filesystem::exists(std::filesystem::path(g_app.configPath)))
    {
        os << " size=" << std::filesystem::file_size(std::filesystem::path(g_app.configPath));
    }
    os
        << " interval_minutes=" << g_app.config.intervalMinutes
        << " duration_ms=" << g_app.config.animationDurationMs
        << " fade_cycles=" << g_app.config.fadeCycles
        << " peak_hold_ms=" << g_app.config.peakHoldMs
        << " code_red_flash_cycle_ms=" << g_app.config.codeRedFlashCycleMs
        << " code_red_flash_count=" << g_app.config.codeRedFlashCount
        << " font_size_percent=" << g_app.config.fontSizePercent
        << " code_red_monitor_id=" << SanitizeLogText(WideToUtf8(g_app.config.codeRedMonitorId))
        << " adapter_mode=" << (g_app.config.networkAutoSelect ? "auto" : "manual")
        << " adapter_id=" << SanitizeLogText(WideToUtf8(g_app.config.manualAdapterId))
        << " top_color=" << SanitizeLogText(WideToUtf8(ColorToHex(g_app.config.gradientTop)))
        << " bottom_color=" << SanitizeLogText(WideToUtf8(ColorToHex(g_app.config.gradientBottom)))
        << " text_color=" << SanitizeLogText(WideToUtf8(ColorToHex(g_app.config.textColor)))
        << " zh_font=" << SanitizeLogText(WideToUtf8(g_app.config.chineseFontName))
        << " en_font=" << SanitizeLogText(WideToUtf8(g_app.config.englishFontName))
        << " message=" << SanitizeLogText(WideToUtf8(g_app.config.message));
    WriteLogLine(os.str());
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

const std::vector<std::wstring>& GetChineseFonts()
{
    static const std::vector<std::wstring> fonts = {
        L"Microsoft YaHei",
        L"SimSun",
        L"KaiTi"
    };
    return fonts;
}

const std::vector<std::wstring>& GetEnglishFonts()
{
    static const std::vector<std::wstring> fonts = {
        L"Times New Roman",
        L"Consolas",
        L"Microsoft YaHei"
    };
    return fonts;
}

bool IsSupportedChineseFont(const std::wstring& fontName)
{
    const auto& fonts = GetChineseFonts();
    return std::find(fonts.begin(), fonts.end(), fontName) != fonts.end();
}

bool IsSupportedEnglishFont(const std::wstring& fontName)
{
    const auto& fonts = GetEnglishFonts();
    return std::find(fonts.begin(), fonts.end(), fontName) != fonts.end();
}

bool IsLikelyChineseCharacter(wchar_t ch)
{
    const unsigned int code = static_cast<unsigned int>(ch);
    return
        (code >= 0x3400 && code <= 0x4DBF) ||
        (code >= 0x4E00 && code <= 0x9FFF) ||
        (code >= 0xF900 && code <= 0xFAFF) ||
        (code >= 0x3000 && code <= 0x303F) ||
        (code >= 0xFF00 && code <= 0xFFEF);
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
        L"[code_red]\n"
        L"flash_cycle_ms=60\n"
        L"flash_count=6\n"
        L"\n"
        L"[display]\n"
        L"top_color=#3CA95E\n"
        L"bottom_color=#124B2A\n"
        L"text_color=#FFFFFF\n"
        L"chinese_font_name=Microsoft YaHei\n"
        L"english_font_name=Times New Roman\n"
        L"font_size_percent=100\n"
        L"message=\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b\\n\u6d3b\u52a8\u80a9\u9888\uff0c\u559d\u70b9\u6c34\uff0c\u770b\u5411\u8fdc\u5904\n"
        L"code_red_monitor_id=\n"
        L"\n"
        L"[network]\n"
        L"adapter_mode=auto\n"
        L"adapter_id=\n";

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
    bool hasChineseFont = false;
    bool hasEnglishFont = false;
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
            else if (section == L"code_red" && key == L"flash_cycle_ms")
            {
                config.codeRedFlashCycleMs = std::stoi(value);
            }
            else if (section == L"code_red" && key == L"flash_count")
            {
                config.codeRedFlashCount = std::stoi(value);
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
            else if (section == L"display" && key == L"text_color")
            {
                ParseColor(value, config.textColor);
            }
            else if (section == L"display" && key == L"font_name")
            {
                config.chineseFontName = value;
                config.englishFontName = value;
            }
            else if (section == L"display" && key == L"chinese_font_name")
            {
                config.chineseFontName = value;
                hasChineseFont = true;
            }
            else if (section == L"display" && key == L"english_font_name")
            {
                config.englishFontName = value;
                hasEnglishFont = true;
            }
            else if (section == L"display" && key == L"font_size_percent")
            {
                config.fontSizePercent = std::stoi(value);
            }
            else if (section == L"display" && key == L"code_red_monitor_id")
            {
                config.codeRedMonitorId = value;
            }
            else if (section == L"network" && key == L"adapter_mode")
            {
                const std::wstring mode = Trim(value);
                config.networkAutoSelect = !(mode == L"manual");
            }
            else if (section == L"network" && key == L"adapter_id")
            {
                config.manualAdapterId = value;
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
    config.codeRedFlashCycleMs = std::clamp(config.codeRedFlashCycleMs, 60, 2000);
    config.codeRedFlashCount = std::clamp(config.codeRedFlashCount, 1, 100);
    config.fontSizePercent = std::clamp(config.fontSizePercent, 50, 300);
    if (!hasChineseFont && !IsSupportedChineseFont(config.chineseFontName))
    {
        config.chineseFontName = L"Microsoft YaHei";
    }
    if (!hasEnglishFont && !IsSupportedEnglishFont(config.englishFontName))
    {
        config.englishFontName = L"Times New Roman";
    }
    if (!IsSupportedChineseFont(config.chineseFontName))
    {
        config.chineseFontName = L"Microsoft YaHei";
    }
    if (!IsSupportedEnglishFont(config.englishFontName))
    {
        config.englishFontName = L"Times New Roman";
    }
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
        << L"[code_red]\n"
        << L"flash_cycle_ms=" << config.codeRedFlashCycleMs << L"\n"
        << L"flash_count=" << config.codeRedFlashCount << L"\n\n"
        << L"[display]\n"
        << L"top_color=" << ColorToHex(config.gradientTop) << L"\n"
        << L"bottom_color=" << ColorToHex(config.gradientBottom) << L"\n"
        << L"text_color=" << ColorToHex(config.textColor) << L"\n"
        << L"chinese_font_name=" << config.chineseFontName << L"\n"
        << L"english_font_name=" << config.englishFontName << L"\n"
        << L"font_size_percent=" << config.fontSizePercent << L"\n"
        << L"message=" << EscapeMessage(config.message) << L"\n"
        << L"code_red_monitor_id=" << config.codeRedMonitorId << L"\n\n"
        << L"[network]\n"
        << L"adapter_mode=" << (config.networkAutoSelect ? L"auto" : L"manual") << L"\n"
        << L"adapter_id=" << config.manualAdapterId << L"\n";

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
    LogConfigSnapshot("load");
}

void SaveCurrentConfig()
{
    SaveConfigFile(g_app.configPath, g_app.config);
    LogConfigSnapshot("save");
}

void DestroyOverlayWindows();
bool ShowReminderNow(bool codeRedMode);

bool ShouldTriggerCodeRedNow()
{
    const ULONGLONG now = GetTickCount64();
    if (now - g_app.lastCodeRedTick < 1000)
    {
        std::ostringstream os;
        os << "FILTER code_red_dedup blocked elapsed_ms=" << (now - g_app.lastCodeRedTick);
        WriteLogLine(os.str());
        return false;
    }
    g_app.lastCodeRedTick = now;
    return true;
}

bool TriggerCodeRed(const char* sourceTag)
{
    if (!ShouldTriggerCodeRedNow())
    {
        std::ostringstream os;
        os << "TRIGGER source=" << sourceTag << " result=blocked_dedup";
        WriteLogLine(os.str());
        return false;
    }

    const bool shown = ShowReminderNow(true);
    std::ostringstream os;
    os << "TRIGGER source=" << sourceTag << " popup=" << (shown ? "shown" : "failed");
    WriteLogLine(os.str());
    return shown;
}

std::string InAddrToString(in_addr addr)
{
    char ip[INET_ADDRSTRLEN]{};
    inet_ntop(AF_INET, &addr, ip, sizeof(ip));
    return ip;
}

in_addr PrefixToMask(ULONG prefixLength)
{
    in_addr mask{};
    if (prefixLength == 0)
    {
        mask.s_addr = 0;
        return mask;
    }

    if (prefixLength >= 32)
    {
        mask.s_addr = 0xFFFFFFFF;
        return mask;
    }

    const uint32_t hostMask = 0xFFFFFFFFu << (32 - prefixLength);
    mask.s_addr = htonl(hostMask);
    return mask;
}

std::wstring ToLowerWide(std::wstring value)
{
    for (wchar_t& ch : value)
    {
        ch = static_cast<wchar_t>(towlower(ch));
    }
    return value;
}

bool HasVirtualKeyword(const std::wstring& textLower)
{
    static const wchar_t* keywords[] = {
        L"vpn", L"tap", L"tun", L"hyper-v", L"hyperv", L"vmware", L"virtualbox", L"vethernet", L"host-only", L"host only"
    };

    for (const wchar_t* keyword : keywords)
    {
        if (textLower.find(keyword) != std::wstring::npos)
        {
            return true;
        }
    }
    return false;
}

std::wstring AdapterIdToWide(const char* adapterId)
{
    if (!adapterId)
    {
        return L"";
    }

    const int required = MultiByteToWideChar(CP_ACP, 0, adapterId, -1, nullptr, 0);
    if (required <= 1)
    {
        return L"";
    }

    std::wstring wide(static_cast<size_t>(required - 1), L'\0');
    MultiByteToWideChar(CP_ACP, 0, adapterId, -1, wide.data(), required);
    return wide;
}

DWORD GetDefaultRouteIfIndex()
{
    sockaddr_in dest{};
    dest.sin_family = AF_INET;
    InetPtonA(AF_INET, "8.8.8.8", &dest.sin_addr);
    DWORD ifIndex = 0;
    if (GetBestInterfaceEx(reinterpret_cast<sockaddr*>(&dest), &ifIndex) != NO_ERROR)
    {
        return 0;
    }
    return ifIndex;
}

std::vector<NetworkAdapterInfo> EnumerateLanAdapters(DWORD defaultIfIndex)
{
    std::vector<NetworkAdapterInfo> adaptersOut;

    ULONG size = 0;
    GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_INCLUDE_GATEWAYS, nullptr, nullptr, &size);
    std::vector<unsigned char> buffer(size);
    auto* adapters = reinterpret_cast<IP_ADAPTER_ADDRESSES*>(buffer.data());
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_INCLUDE_PREFIX | GAA_FLAG_INCLUDE_GATEWAYS, nullptr, adapters, &size) != NO_ERROR)
    {
        return adaptersOut;
    }

    for (auto* adapter = adapters; adapter; adapter = adapter->Next)
    {
        NetworkAdapterInfo info{};
        info.adapterId = AdapterIdToWide(adapter->AdapterName);
        info.friendlyName = adapter->FriendlyName ? adapter->FriendlyName : L"";
        info.description = adapter->Description ? adapter->Description : L"";
        info.ifIndex = adapter->IfIndex;
        info.ifType = adapter->IfType;
        info.isUp = (adapter->OperStatus == IfOperStatusUp);
        info.isLoopback = (adapter->IfType == IF_TYPE_SOFTWARE_LOOPBACK);

        const std::wstring lowerCombined = ToLowerWide(info.friendlyName + L" " + info.description + L" " + info.adapterId);
        info.likelyVirtual = HasVirtualKeyword(lowerCombined);

        bool foundIpv4 = false;
        for (auto* unicast = adapter->FirstUnicastAddress; unicast; unicast = unicast->Next)
        {
            if (!unicast->Address.lpSockaddr || unicast->Address.lpSockaddr->sa_family != AF_INET)
            {
                continue;
            }

            auto* ipv4 = reinterpret_cast<sockaddr_in*>(unicast->Address.lpSockaddr);
            info.ip = ipv4->sin_addr;
            info.mask = PrefixToMask(unicast->OnLinkPrefixLength);
            info.broadcast.s_addr = info.ip.s_addr | ~info.mask.s_addr;
            foundIpv4 = true;
            break;
        }
        if (!foundIpv4)
        {
            continue;
        }

        for (auto* gateway = adapter->FirstGatewayAddress; gateway; gateway = gateway->Next)
        {
            if (!gateway->Address.lpSockaddr || gateway->Address.lpSockaddr->sa_family != AF_INET)
            {
                continue;
            }

            auto* gw = reinterpret_cast<sockaddr_in*>(gateway->Address.lpSockaddr);
            info.gateway = gw->sin_addr;
            info.hasGateway = true;
            break;
        }

        info.score = 0;
        info.score += info.isUp ? 100 : -100;
        info.score += (info.ifIndex == defaultIfIndex && defaultIfIndex != 0) ? 80 : 0;
        info.score += info.hasGateway ? 30 : -20;
        info.score += (info.ifType == IF_TYPE_ETHERNET_CSMACD || info.ifType == IF_TYPE_IEEE80211) ? 40 : 0;
        info.score += info.isLoopback ? -300 : 0;
        info.score += info.likelyVirtual ? -120 : 0;

        if (lowerCombined.find(L"wlan") != std::wstring::npos ||
            lowerCombined.find(L"wi-fi") != std::wstring::npos ||
            lowerCombined.find(L"wifi") != std::wstring::npos ||
            lowerCombined.find(L"ethernet") != std::wstring::npos)
        {
            info.score += 20;
        }

        adaptersOut.push_back(info);
    }

    return adaptersOut;
}

bool ConfigureBroadcastAdapterSelection()
{
    g_app.hasSelectedAdapter = false;
    g_app.discoveredAdapters.clear();

    const DWORD defaultIfIndex = GetDefaultRouteIfIndex();
    g_app.discoveredAdapters = EnumerateLanAdapters(defaultIfIndex);
    if (g_app.discoveredAdapters.empty())
    {
        g_app.broadcastAddress = {};
        g_app.broadcastAddress.sin_family = AF_INET;
        g_app.broadcastAddress.sin_port = htons(kBroadcastPort);
        g_app.broadcastAddress.sin_addr.s_addr = INADDR_BROADCAST;
        WriteLogLine("ADAPTER none_found fallback=255.255.255.255");
        return false;
    }

    auto logCandidate = [&](const NetworkAdapterInfo& candidate)
    {
        std::ostringstream os;
        os
            << "ADAPTER candidate"
            << " id=" << SanitizeLogText(WideToUtf8(candidate.adapterId))
            << " name=" << SanitizeLogText(WideToUtf8(candidate.friendlyName))
            << " ifindex=" << candidate.ifIndex
            << " up=" << (candidate.isUp ? "1" : "0")
            << " loopback=" << (candidate.isLoopback ? "1" : "0")
            << " virtual=" << (candidate.likelyVirtual ? "1" : "0")
            << " ip=" << InAddrToString(candidate.ip)
            << " mask=" << InAddrToString(candidate.mask)
            << " gateway=" << (candidate.hasGateway ? InAddrToString(candidate.gateway) : "none")
            << " broadcast=" << InAddrToString(candidate.broadcast)
            << " score=" << candidate.score;
        WriteLogLine(os.str());
    };

    for (const auto& candidate : g_app.discoveredAdapters)
    {
        logCandidate(candidate);
    }

    std::vector<const NetworkAdapterInfo*> candidatePtrs;
    candidatePtrs.reserve(g_app.discoveredAdapters.size());
    for (const auto& adapter : g_app.discoveredAdapters)
    {
        candidatePtrs.push_back(&adapter);
    }

    const NetworkAdapterInfo* selected = nullptr;
    if (!g_app.config.networkAutoSelect && !g_app.config.manualAdapterId.empty())
    {
        for (const auto* candidate : candidatePtrs)
        {
            if (candidate->adapterId == g_app.config.manualAdapterId)
            {
                selected = candidate;
                break;
            }
        }
        if (!selected)
        {
            WriteLogLine("ADAPTER manual_selection_not_found fallback=auto");
        }
    }

    if (!selected)
    {
        auto pickHighest = [&](bool allowVirtual, bool allowLoopback) -> const NetworkAdapterInfo*
        {
            const NetworkAdapterInfo* best = nullptr;
            for (const auto* candidate : candidatePtrs)
            {
                if (!allowLoopback && candidate->isLoopback)
                {
                    continue;
                }
                if (!allowVirtual && candidate->likelyVirtual)
                {
                    continue;
                }
                if (!best || candidate->score > best->score)
                {
                    best = candidate;
                }
            }
            return best;
        };

        selected = pickHighest(false, false);
        if (!selected) selected = pickHighest(true, false);
        if (!selected) selected = pickHighest(true, true);
    }

    if (!selected)
    {
        g_app.broadcastAddress = {};
        g_app.broadcastAddress.sin_family = AF_INET;
        g_app.broadcastAddress.sin_port = htons(kBroadcastPort);
        g_app.broadcastAddress.sin_addr.s_addr = INADDR_BROADCAST;
        WriteLogLine("ADAPTER selection_failed fallback=255.255.255.255");
        return false;
    }

    g_app.selectedAdapter = *selected;
    g_app.hasSelectedAdapter = true;
    g_app.broadcastAddress = {};
    g_app.broadcastAddress.sin_family = AF_INET;
    g_app.broadcastAddress.sin_port = htons(kBroadcastPort);
    g_app.broadcastAddress.sin_addr = selected->broadcast;

    std::ostringstream selectedLog;
    selectedLog
        << "ADAPTER selected mode=" << (g_app.config.networkAutoSelect ? "auto" : "manual")
        << " id=" << SanitizeLogText(WideToUtf8(selected->adapterId))
        << " name=" << SanitizeLogText(WideToUtf8(selected->friendlyName))
        << " ipv4=" << InAddrToString(selected->ip)
        << " mask=" << InAddrToString(selected->mask)
        << " gateway=" << (selected->hasGateway ? InAddrToString(selected->gateway) : "none")
        << " broadcast=" << InAddrToString(selected->broadcast);
    WriteLogLine(selectedLog.str());
    return true;
}

BOOL CALLBACK CollectMonitorInfoProc(HMONITOR monitor, HDC, LPRECT, LPARAM lParam)
{
    auto* monitors = reinterpret_cast<std::vector<DisplayMonitorInfo>*>(lParam);
    if (!monitors)
    {
        return TRUE;
    }

    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
    {
        return TRUE;
    }

    DisplayMonitorInfo monitorInfo{};
    monitorInfo.handle = monitor;
    monitorInfo.deviceName = info.szDevice;
    monitorInfo.bounds = info.rcMonitor;
    monitorInfo.isPrimary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;

    const int width = static_cast<int>(info.rcMonitor.right - info.rcMonitor.left);
    const int height = static_cast<int>(info.rcMonitor.bottom - info.rcMonitor.top);
    std::wostringstream label;
    label << info.szDevice << L" (" << width << L"x" << height << L")";
    if (monitorInfo.isPrimary)
    {
        label << L" [Primary]";
    }
    monitorInfo.displayName = label.str();

    monitors->push_back(std::move(monitorInfo));
    return TRUE;
}

void RefreshDiscoveredMonitors()
{
    g_app.discoveredMonitors.clear();
    EnumDisplayMonitors(nullptr, nullptr, CollectMonitorInfoProc, reinterpret_cast<LPARAM>(&g_app.discoveredMonitors));
}

void RefreshDiscoveredAdaptersForUi()
{
    const DWORD defaultIfIndex = GetDefaultRouteIfIndex();
    g_app.discoveredAdapters = EnumerateLanAdapters(defaultIfIndex);
    std::sort(
        g_app.discoveredAdapters.begin(),
        g_app.discoveredAdapters.end(),
        [](const NetworkAdapterInfo& lhs, const NetworkAdapterInfo& rhs)
        {
            return lhs.score > rhs.score;
        });
}

bool InitBroadcastSocket()
{
    ConfigureBroadcastAdapterSelection();

    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
    {
        return false;
    }
    g_app.winsockReady = true;

    g_app.broadcastSocket = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (g_app.broadcastSocket == INVALID_SOCKET)
    {
        return false;
    }

    BOOL allowBroadcast = TRUE;
    setsockopt(g_app.broadcastSocket, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char*>(&allowBroadcast), sizeof(allowBroadcast));

    u_long nonBlocking = 1;
    ioctlsocket(g_app.broadcastSocket, FIONBIO, &nonBlocking);

    sockaddr_in bindAddress{};
    bindAddress.sin_family = AF_INET;
    bindAddress.sin_port = htons(kBroadcastPort);
    bindAddress.sin_addr.s_addr = INADDR_ANY;
    if (bind(g_app.broadcastSocket, reinterpret_cast<sockaddr*>(&bindAddress), sizeof(bindAddress)) == SOCKET_ERROR)
    {
        std::ostringstream os;
        os << "SOCKET bind_failed error=" << WSAGetLastError();
        WriteLogLine(os.str());
        return false;
    }

    std::ostringstream initLog;
    initLog << "SOCKET broadcast_initialized local_bind=0.0.0.0:41041 destination=" << SockaddrToString(g_app.broadcastAddress);
    WriteLogLine(initLog.str());
    return true;
}

void CloseBroadcastSocket()
{
    if (g_app.broadcastSocket != INVALID_SOCKET)
    {
        closesocket(g_app.broadcastSocket);
        g_app.broadcastSocket = INVALID_SOCKET;
    }
    if (g_app.winsockReady)
    {
        WSACleanup();
        g_app.winsockReady = false;
    }
}

void ReinitializeBroadcastSocket()
{
    CloseBroadcastSocket();
    if (!InitBroadcastSocket())
    {
        WriteLogLine("SOCKET reinit_failed");
    }
}

void SendCodeRedBroadcast()
{
    if (g_app.broadcastSocket == INVALID_SOCKET)
    {
        WriteLogLine("SEND skipped socket_invalid");
        return;
    }

    sockaddr_in local{};
    int localLen = sizeof(local);
    if (getsockname(g_app.broadcastSocket, reinterpret_cast<sockaddr*>(&local), &localLen) == 0)
    {
        std::ostringstream localLog;
        localLog << "SEND local_endpoint=" << SockaddrToString(local);
        WriteLogLine(localLog.str());
    }

    std::ostringstream preLog;
    preLog
        << "SEND destination=" << SockaddrToString(g_app.broadcastAddress)
        << " payload=" << kCodeRedPacket;
    WriteLogLine(preLog.str());

    const int sent = sendto(
        g_app.broadcastSocket,
        kCodeRedPacket,
        static_cast<int>(strlen(kCodeRedPacket)),
        0,
        reinterpret_cast<const sockaddr*>(&g_app.broadcastAddress),
        sizeof(g_app.broadcastAddress));

    if (sent == SOCKET_ERROR)
    {
        std::ostringstream failLog;
        failLog << "SEND failed error=" << WSAGetLastError();
        WriteLogLine(failLog.str());
        return;
    }

    std::ostringstream okLog;
    okLog << "SEND ok bytes=" << sent;
    WriteLogLine(okLog.str());
}

int GetCurrentDayKey()
{
    SYSTEMTIME localTime{};
    GetLocalTime(&localTime);
    return localTime.wYear * 10000 + localTime.wMonth * 100 + localTime.wDay;
}

std::wstring FormatElapsedHms(ULONGLONG elapsedMs)
{
    const ULONGLONG totalSeconds = elapsedMs / 1000ULL;
    const ULONGLONG hours = totalSeconds / 3600ULL;
    const ULONGLONG minutes = (totalSeconds / 60ULL) % 60ULL;
    const ULONGLONG seconds = totalSeconds % 60ULL;

    wchar_t buffer[16]{};
    swprintf_s(
        buffer,
        L"%02llu:%02llu:%02llu",
        static_cast<unsigned long long>(hours),
        static_cast<unsigned long long>(minutes),
        static_cast<unsigned long long>(seconds));
    return buffer;
}

void CaptureGlobalInputBaseline()
{
    GetCursorPos(&g_app.inputBaselineCursor);
    for (int i = 0; i < 256; ++i)
    {
        g_app.inputBaselineKeyDown[i] = (GetAsyncKeyState(i) & 0x8000) != 0;
    }
    g_app.hasInputBaseline = true;
}

void UpdateWorkTimeWidget()
{
    if (!g_app.workTimeLabel || !IsWindow(g_app.workTimeLabel))
    {
        return;
    }

    ULONGLONG elapsedMs = g_app.workAccumulatedMs;
    if (g_app.workTimeRunning)
    {
        const ULONGLONG now = GetTickCount64();
        if (now > g_app.workLastTick)
        {
            elapsedMs += (now - g_app.workLastTick);
        }
    }

    const std::wstring text = FormatElapsedHms(elapsedMs);
    SetWindowTextW(g_app.workTimeLabel, text.c_str());
}

void PauseWorkTimeTracking()
{
    if (!g_app.workTimeRunning)
    {
        return;
    }

    const ULONGLONG now = GetTickCount64();
    if (now > g_app.workLastTick)
    {
        g_app.workAccumulatedMs += (now - g_app.workLastTick);
    }
    g_app.workLastTick = now;
    g_app.workTimeRunning = false;
    UpdateWorkTimeWidget();
}

void PollWorkTimeTracking()
{
    const int dayKey = GetCurrentDayKey();
    if (g_app.workDayKey != dayKey)
    {
        g_app.workDayKey = dayKey;
        g_app.workAccumulatedMs = 0;
        g_app.workTimeRunning = false;
        g_app.workLastTick = GetTickCount64();
        CaptureGlobalInputBaseline();
        UpdateWorkTimeWidget();
        return;
    }

    if (!g_app.hasInputBaseline)
    {
        CaptureGlobalInputBaseline();
        g_app.workLastTick = GetTickCount64();
        UpdateWorkTimeWidget();
        return;
    }

    bool inputTriggered = false;
    POINT currentCursor{};
    GetCursorPos(&currentCursor);
    if (currentCursor.x != g_app.inputBaselineCursor.x || currentCursor.y != g_app.inputBaselineCursor.y)
    {
        inputTriggered = true;
    }

    for (int i = 0; i < 256 && !inputTriggered; ++i)
    {
        const bool keyDown = (GetAsyncKeyState(i) & 0x8000) != 0;
        if (keyDown && !g_app.inputBaselineKeyDown[i])
        {
            inputTriggered = true;
        }
    }

    const ULONGLONG now = GetTickCount64();
    if (g_app.waitingDismissInput)
    {
        PauseWorkTimeTracking();
    }
    else if (!g_app.workTimeRunning && inputTriggered)
    {
        g_app.workTimeRunning = true;
        g_app.workLastTick = now;
    }
    else if (g_app.workTimeRunning)
    {
        if (now > g_app.workLastTick)
        {
            g_app.workAccumulatedMs += (now - g_app.workLastTick);
        }
        g_app.workLastTick = now;
    }

    g_app.inputBaselineCursor = currentCursor;
    for (int i = 0; i < 256; ++i)
    {
        g_app.inputBaselineKeyDown[i] = (GetAsyncKeyState(i) & 0x8000) != 0;
    }
    UpdateWorkTimeWidget();
}

void PollCodeRedBroadcast()
{
    if (g_app.broadcastSocket == INVALID_SOCKET)
    {
        return;
    }

    char buffer[128]{};
    for (;;)
    {
        sockaddr_in from{};
        int fromLen = sizeof(from);
        const int received = recvfrom(g_app.broadcastSocket, buffer, sizeof(buffer) - 1, 0, reinterpret_cast<sockaddr*>(&from), &fromLen);
        if (received == SOCKET_ERROR)
        {
            if (WSAGetLastError() == WSAEWOULDBLOCK)
            {
                break;
            }
            std::ostringstream os;
            os << "RECV socket_error=" << WSAGetLastError();
            WriteLogLine(os.str());
            return;
        }

        buffer[received] = '\0';
        const bool parsed = strcmp(buffer, kCodeRedPacket) == 0;
        std::ostringstream recvLog;
        recvLog
            << "RECV from=" << SockaddrToString(from)
            << " bytes=" << received
            << " payload=" << SanitizeLogText(buffer)
            << " parsed=" << (parsed ? "1" : "0");
        WriteLogLine(recvLog.str());

        if (parsed)
        {
            TriggerCodeRed("network_recv");
        }
    }
}

LRESULT CALLBACK BroadcastWndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
    switch (msg)
    {
    case WM_CREATE:
    {
        g_app.workTimeLabel = CreateWindowW(
            L"STATIC",
            L"00:00:00",
            WS_CHILD | WS_VISIBLE | WS_BORDER | SS_CENTER | SS_CENTERIMAGE,
            0,
            0,
            90,
            30,
            hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_WORKTIME_LABEL)),
            g_app.instance,
            nullptr);
        CreateWindowW(
            L"BUTTON",
            L"Code Red",
            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            0,
            34,
            90,
            30,
            hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BROADCAST_BUTTON)),
            g_app.instance,
            nullptr);

        g_app.workTimeFont = CreateFontW(
            -14, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            FF_MODERN, L"Consolas");
        g_app.broadcastButtonFont = CreateFontW(
            -14, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
            FF_DONTCARE, L"Segoe UI");

        if (g_app.workTimeLabel && g_app.workTimeFont)
        {
            SendMessageW(g_app.workTimeLabel, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.workTimeFont), TRUE);
        }
        HWND button = GetDlgItem(hwnd, IDC_BROADCAST_BUTTON);
        if (button && g_app.broadcastButtonFont)
        {
            SendMessageW(button, WM_SETFONT, reinterpret_cast<WPARAM>(g_app.broadcastButtonFont), TRUE);
        }
        UpdateWorkTimeWidget();
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wParam) == IDC_BROADCAST_BUTTON)
        {
            TriggerCodeRed("desktop_button");
            SendCodeRedBroadcast();
            return 0;
        }
        break;
    case WM_DESTROY:
        g_app.workTimeLabel = nullptr;
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

void RepositionBroadcastWindow()
{
    if (!g_app.broadcastWindow || !IsWindow(g_app.broadcastWindow))
    {
        return;
    }

    RECT workArea{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);
    const int width = 90;
    const int height = 64;
    const int x = workArea.right - width - 12;
    const int y = workArea.bottom - height - 12;
    SetWindowPos(g_app.broadcastWindow, HWND_TOPMOST, x, y, width, height, SWP_SHOWWINDOW);
}

void CreateBroadcastWindow()
{
    g_app.broadcastWindow = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        kBroadcastWindowClass,
        L"CodeRedWidget",
        WS_POPUP,
        0,
        0,
        90,
        64,
        nullptr,
        nullptr,
        g_app.instance,
        nullptr);

    if (g_app.broadcastWindow)
    {
        RepositionBroadcastWindow();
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
    PauseWorkTimeTracking();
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
        const COLORREF textColor = data ? data->textColor : g_app.config.textColor;
        SetTextColor(hdc, textColor);

        const int height = rect.bottom - rect.top;
        const int sizePercent = std::clamp(data ? data->fontSizePercent : g_app.config.fontSizePercent, 50, 300);
        const int baseFontSize = std::max(44, height / 10);
        const int fontSize = std::max(24, (baseFontSize * sizePercent) / 100);

        HFONT chineseFont = CreateFontW(
            fontSize, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
            VARIABLE_PITCH, (data && !data->chineseFontName.empty()) ? data->chineseFontName.c_str() : g_app.config.chineseFontName.c_str());
        HFONT englishFont = CreateFontW(
            fontSize, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_OUTLINE_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
            VARIABLE_PITCH, (data && !data->englishFontName.empty()) ? data->englishFontName.c_str() : g_app.config.englishFontName.c_str());

        const std::wstring message = data ? data->message : L"\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b";

        RECT textRect{
            rect.left + (rect.right - rect.left) / 10,
            rect.top + (rect.bottom - rect.top) / 4,
            rect.right - (rect.right - rect.left) / 10,
            rect.bottom - (rect.bottom - rect.top) / 4
        };

        struct RenderRun
        {
            std::wstring text;
            bool useChineseFont = false;
            int width = 0;
        };
        struct RenderLine
        {
            std::vector<RenderRun> runs;
            int width = 0;
        };

        auto measureChar = [&](wchar_t ch, bool useChineseFont) -> int
        {
            HFONT targetFont = useChineseFont ? chineseFont : englishFont;
            HFONT old = static_cast<HFONT>(SelectObject(hdc, targetFont));
            SIZE size{};
            GetTextExtentPoint32W(hdc, &ch, 1, &size);
            SelectObject(hdc, old);
            return size.cx;
        };

        auto appendCharToLine = [&](RenderLine& line, wchar_t ch, bool useChineseFont, int width)
        {
            if (!line.runs.empty() && line.runs.back().useChineseFont == useChineseFont)
            {
                line.runs.back().text.push_back(ch);
                line.runs.back().width += width;
            }
            else
            {
                RenderRun run{};
                run.text.push_back(ch);
                run.useChineseFont = useChineseFont;
                run.width = width;
                line.runs.push_back(std::move(run));
            }
            line.width += width;
        };

        const int textAreaWidth = static_cast<int>(textRect.right - textRect.left);
        const int textAreaHeight = static_cast<int>(textRect.bottom - textRect.top);
        const int maxWidth = std::max(100, textAreaWidth);
        std::vector<RenderLine> lines;
        RenderLine currentLine{};
        for (wchar_t ch : message)
        {
            if (ch == L'\r')
            {
                continue;
            }
            if (ch == L'\n')
            {
                lines.push_back(std::move(currentLine));
                currentLine = RenderLine{};
                continue;
            }

            const bool useChineseFont = IsLikelyChineseCharacter(ch);
            const int charWidth = measureChar(ch, useChineseFont);

            if (currentLine.width > 0 && currentLine.width + charWidth > maxWidth)
            {
                lines.push_back(std::move(currentLine));
                currentLine = RenderLine{};
            }
            appendCharToLine(currentLine, ch, useChineseFont, charWidth);
        }
        lines.push_back(std::move(currentLine));
        if (lines.empty())
        {
            lines.push_back(RenderLine{});
        }

        TEXTMETRICW tmZh{};
        TEXTMETRICW tmEn{};
        HFONT old = static_cast<HFONT>(SelectObject(hdc, chineseFont));
        GetTextMetricsW(hdc, &tmZh);
        SelectObject(hdc, englishFont);
        GetTextMetricsW(hdc, &tmEn);
        SelectObject(hdc, old);

        const int lineHeight = std::max(static_cast<int>(tmZh.tmHeight), static_cast<int>(tmEn.tmHeight)) + 4;
        const int textHeight = static_cast<int>(lines.size()) * lineHeight;
        int y = static_cast<int>(textRect.top) + std::max(0, (textAreaHeight - textHeight) / 2);

        for (const auto& line : lines)
        {
            int x = textRect.left + std::max(0, (maxWidth - line.width) / 2);
            for (const auto& run : line.runs)
            {
                HFONT targetFont = run.useChineseFont ? chineseFont : englishFont;
                HFONT oldRun = static_cast<HFONT>(SelectObject(hdc, targetFont));
                TextOutW(hdc, x, y, run.text.c_str(), static_cast<int>(run.text.size()));
                SelectObject(hdc, oldRun);
                x += run.width;
            }
            y += lineHeight;
            if (y > textRect.bottom)
            {
                break;
            }
        }

        DeleteObject(chineseFont);
        DeleteObject(englishFont);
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
    auto* data = new OverlayWindowData{
        g_app.activeVisual.message,
        g_app.activeVisual.gradientTop,
        g_app.activeVisual.gradientBottom,
        g_app.activeVisual.textColor,
        g_app.activeVisual.chineseFontName,
        g_app.activeVisual.englishFontName,
        g_app.activeVisual.fontSizePercent };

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

BOOL CALLBACK CreateCodeRedOverlayForSelectedMonitor(HMONITOR monitor, HDC hdc, LPRECT rect, LPARAM lParam)
{
    const auto* selectedMonitorId = reinterpret_cast<const std::wstring*>(lParam);
    if (!selectedMonitorId || selectedMonitorId->empty())
    {
        return CreateOverlayForMonitor(monitor, hdc, rect, lParam);
    }

    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info))
    {
        return TRUE;
    }

    if (*selectedMonitorId == info.szDevice)
    {
        return CreateOverlayForMonitor(monitor, hdc, rect, lParam);
    }
    return TRUE;
}

bool ShowReminderNow(bool codeRedMode)
{
    g_app.activeCodeRed = codeRedMode;
    if (codeRedMode)
    {
        g_app.activeVisual.message = kCodeRedMessage;
        g_app.activeVisual.gradientTop = kCodeRedTop;
        g_app.activeVisual.gradientBottom = kCodeRedBottom;
        g_app.activeVisual.chineseFontName = g_app.config.chineseFontName;
        g_app.activeVisual.englishFontName = g_app.config.englishFontName;
        g_app.activeVisual.fontSizePercent = g_app.config.fontSizePercent;
        g_app.activeVisual.textColor = RGB(0, 0, 0);
    }
    else
    {
        g_app.activeVisual.message = g_app.config.message;
        g_app.activeVisual.gradientTop = g_app.config.gradientTop;
        g_app.activeVisual.gradientBottom = g_app.config.gradientBottom;
        g_app.activeVisual.chineseFontName = g_app.config.chineseFontName;
        g_app.activeVisual.englishFontName = g_app.config.englishFontName;
        g_app.activeVisual.fontSizePercent = g_app.config.fontSizePercent;
        g_app.activeVisual.textColor = g_app.config.textColor;
    }

    std::ostringstream visualLog;
    visualLog
        << "VISUAL mode=" << (codeRedMode ? "code_red" : "normal")
        << " text_color=" << WideToUtf8(ColorToHex(g_app.activeVisual.textColor))
        << " zh_font=" << SanitizeLogText(WideToUtf8(g_app.activeVisual.chineseFontName))
        << " en_font=" << SanitizeLogText(WideToUtf8(g_app.activeVisual.englishFontName))
        << " font_size_percent=" << g_app.activeVisual.fontSizePercent;
    WriteLogLine(visualLog.str());

    if (g_app.isShowingReminder)
    {
        DestroyOverlayWindows();
    }

    g_app.overlays.clear();
    if (codeRedMode && !g_app.config.codeRedMonitorId.empty())
    {
        EnumDisplayMonitors(nullptr, nullptr, CreateCodeRedOverlayForSelectedMonitor, reinterpret_cast<LPARAM>(&g_app.config.codeRedMonitorId));
        if (g_app.overlays.empty())
        {
            EnumDisplayMonitors(nullptr, nullptr, CreateOverlayForMonitor, 0);
        }
    }
    else
    {
        EnumDisplayMonitors(nullptr, nullptr, CreateOverlayForMonitor, 0);
    }
    if (g_app.overlays.empty())
    {
        MessageBoxW(g_app.mainWindow, L"\u672a\u627e\u5230\u53ef\u7528\u663e\u793a\u5668\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    g_app.isShowingReminder = true;
    g_app.waitingDismissInput = false;
    g_app.animationStartTick = GetTickCount();
    SetTimer(g_app.mainWindow, kOverlayAnimationTimerId, 16, nullptr);
    return true;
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
    ShowReminderNow(false);
}

void UpdateAnimation()
{
    if (g_app.activeCodeRed)
    {
        const int flashCycle = std::max(g_app.config.codeRedFlashCycleMs, 60);
        const int flashCount = std::max(g_app.config.codeRedFlashCount, 1);
        const int totalDuration = flashCycle * flashCount;

        const DWORD elapsed = GetTickCount() - g_app.animationStartTick;
        if (elapsed >= static_cast<DWORD>(totalDuration))
        {
            DestroyOverlayWindows();
            return;
        }

        const DWORD cycleElapsed = elapsed % static_cast<DWORD>(flashCycle);
        const DWORD onDuration = static_cast<DWORD>(std::max(20, flashCycle / 2));
        const BYTE alpha = (cycleElapsed < onDuration) ? 255 : 35;
        UpdateOverlayAlpha(alpha);
        return;
    }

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
    AppendMenuW(menu, MF_STRING, IDM_TRAY_SEND_CODE_RED, L"\u53d1\u9001 Code Red \u5e7f\u64ad");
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

std::wstring BuildAdapterDisplayText(const NetworkAdapterInfo& adapter)
{
    std::wostringstream text;
    text << adapter.friendlyName << L" (" << Utf8ToWide(InAddrToString(adapter.ip)) << L")";
    return text.str();
}

void PopulateAdapterControls(HWND hwnd, const ReminderConfig& config)
{
    HWND modeCombo = GetDlgItem(hwnd, IDC_ADAPTER_MODE_COMBO);
    HWND adapterCombo = GetDlgItem(hwnd, IDC_ADAPTER_COMBO);
    if (!modeCombo || !adapterCombo)
    {
        return;
    }

    SendMessageW(modeCombo, CB_RESETCONTENT, 0, 0);
    SendMessageW(modeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"\u81ea\u52a8\uff08\u63a8\u8350\uff09"));
    SendMessageW(modeCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"\u624b\u52a8\u6307\u5b9a"));
    SendMessageW(modeCombo, CB_SETCURSEL, config.networkAutoSelect ? 0 : 1, 0);

    SendMessageW(adapterCombo, CB_RESETCONTENT, 0, 0);
    int selectedIndex = -1;
    for (size_t i = 0; i < g_app.discoveredAdapters.size(); ++i)
    {
        const std::wstring display = BuildAdapterDisplayText(g_app.discoveredAdapters[i]);
        const LRESULT itemIndex = SendMessageW(adapterCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(display.c_str()));
        SendMessageW(adapterCombo, CB_SETITEMDATA, itemIndex, static_cast<LPARAM>(i));
        if (!config.manualAdapterId.empty() && g_app.discoveredAdapters[i].adapterId == config.manualAdapterId)
        {
            selectedIndex = static_cast<int>(itemIndex);
        }
    }

    if (selectedIndex < 0 && SendMessageW(adapterCombo, CB_GETCOUNT, 0, 0) > 0)
    {
        selectedIndex = 0;
    }
    if (selectedIndex >= 0)
    {
        SendMessageW(adapterCombo, CB_SETCURSEL, selectedIndex, 0);
    }

    EnableWindow(adapterCombo, !config.networkAutoSelect);
}

void PopulateFontControls(HWND hwnd, const ReminderConfig& config)
{
    HWND zhFontCombo = GetDlgItem(hwnd, IDC_CHINESE_FONT_COMBO);
    HWND enFontCombo = GetDlgItem(hwnd, IDC_ENGLISH_FONT_COMBO);
    if (!zhFontCombo || !enFontCombo)
    {
        return;
    }

    SendMessageW(zhFontCombo, CB_RESETCONTENT, 0, 0);
    SendMessageW(enFontCombo, CB_RESETCONTENT, 0, 0);
    int zhSelected = -1;
    int enSelected = -1;

    const auto& zhFonts = GetChineseFonts();
    for (size_t i = 0; i < zhFonts.size(); ++i)
    {
        const LRESULT index = SendMessageW(zhFontCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(zhFonts[i].c_str()));
        if (zhFonts[i] == config.chineseFontName)
        {
            zhSelected = static_cast<int>(index);
        }
    }
    const auto& enFonts = GetEnglishFonts();
    for (size_t i = 0; i < enFonts.size(); ++i)
    {
        const LRESULT index = SendMessageW(enFontCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(enFonts[i].c_str()));
        if (enFonts[i] == config.englishFontName)
        {
            enSelected = static_cast<int>(index);
        }
    }

    if (zhSelected < 0 && SendMessageW(zhFontCombo, CB_GETCOUNT, 0, 0) > 0)
    {
        zhSelected = 0;
    }
    if (enSelected < 0 && SendMessageW(enFontCombo, CB_GETCOUNT, 0, 0) > 0)
    {
        enSelected = 0;
    }
    if (zhSelected >= 0)
    {
        SendMessageW(zhFontCombo, CB_SETCURSEL, zhSelected, 0);
    }
    if (enSelected >= 0)
    {
        SendMessageW(enFontCombo, CB_SETCURSEL, enSelected, 0);
    }
}

void PopulateCodeRedMonitorControl(HWND hwnd, const ReminderConfig& config)
{
    HWND monitorCombo = GetDlgItem(hwnd, IDC_CODERED_MONITOR_COMBO);
    if (!monitorCombo)
    {
        return;
    }

    SendMessageW(monitorCombo, CB_RESETCONTENT, 0, 0);
    const LRESULT allIndex = SendMessageW(
        monitorCombo,
        CB_ADDSTRING,
        0,
        reinterpret_cast<LPARAM>(L"\u6240\u6709\u663e\u793a\u5668\uff08\u9ed8\u8ba4\uff09"));
    int selectedIndex = (config.codeRedMonitorId.empty() ? static_cast<int>(allIndex) : -1);

    for (size_t i = 0; i < g_app.discoveredMonitors.size(); ++i)
    {
        const LRESULT index = SendMessageW(monitorCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(g_app.discoveredMonitors[i].displayName.c_str()));
        if (g_app.discoveredMonitors[i].deviceName == config.codeRedMonitorId)
        {
            selectedIndex = static_cast<int>(index);
        }
    }

    if (selectedIndex < 0)
    {
        selectedIndex = 0;
    }
    SendMessageW(monitorCombo, CB_SETCURSEL, selectedIndex, 0);
}

void PopulateSettingsControls(HWND hwnd, const ReminderConfig& config)
{
    SetDlgItemInt(hwnd, IDC_INTERVAL_EDIT, config.intervalMinutes, FALSE);
    SetDlgItemInt(hwnd, IDC_DURATION_EDIT, config.animationDurationMs, FALSE);
    SetDlgItemInt(hwnd, IDC_CYCLES_EDIT, config.fadeCycles, FALSE);
    SetDlgItemInt(hwnd, IDC_HOLD_EDIT, config.peakHoldMs, FALSE);
    SetDlgItemInt(hwnd, IDC_CODERED_FLASH_MS_EDIT, config.codeRedFlashCycleMs, FALSE);
    SetDlgItemInt(hwnd, IDC_CODERED_FLASH_COUNT_EDIT, config.codeRedFlashCount, FALSE);
    SetDlgItemInt(hwnd, IDC_FONT_SIZE_EDIT, config.fontSizePercent, FALSE);
    SetDlgItemTextW(hwnd, IDC_MESSAGE_EDIT, config.message.c_str());
    SetDlgItemTextW(hwnd, IDC_TOP_COLOR_BUTTON, ColorToHex(config.gradientTop).c_str());
    SetDlgItemTextW(hwnd, IDC_BOTTOM_COLOR_BUTTON, ColorToHex(config.gradientBottom).c_str());
    SetDlgItemTextW(hwnd, IDC_TEXT_COLOR_BUTTON, ColorToHex(config.textColor).c_str());
    InvalidateRect(GetDlgItem(hwnd, IDC_TOP_COLOR_PREVIEW), nullptr, TRUE);
    InvalidateRect(GetDlgItem(hwnd, IDC_BOTTOM_COLOR_PREVIEW), nullptr, TRUE);
    InvalidateRect(GetDlgItem(hwnd, IDC_TEXT_COLOR_PREVIEW), nullptr, TRUE);
    PopulateFontControls(hwnd, config);
    PopulateCodeRedMonitorControl(hwnd, config);
    PopulateAdapterControls(hwnd, config);
}

void CreateSettingsControls(HWND hwnd)
{
    constexpr DWORD labelStyle = WS_CHILD | WS_VISIBLE;
    constexpr DWORD editStyle = WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL;
    constexpr DWORD buttonStyle = WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON;
    constexpr DWORD previewStyle = WS_CHILD | WS_VISIBLE | SS_OWNERDRAW;
    constexpr DWORD comboStyle = WS_CHILD | WS_VISIBLE | WS_BORDER | CBS_DROPDOWNLIST | WS_VSCROLL;

    CreateWindowW(L"STATIC", L"\u63d0\u9192\u95f4\u9694\uff08\u5206\u949f\uff0c\u4ece\u542f\u52a8\u540e\u5f00\u59cb\uff09", labelStyle, 20, 20, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 18, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_INTERVAL_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u6e10\u53d8\u603b\u65f6\u95f4\uff08\u6beb\u79d2\uff09", labelStyle, 20, 58, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 56, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_DURATION_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u6e10\u53d8\u6b21\u6570", labelStyle, 20, 96, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 94, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CYCLES_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u5cf0\u503c\u6301\u7eed\u65f6\u95f4\uff08\u6beb\u79d2\uff09", labelStyle, 20, 134, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 132, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_HOLD_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u4e2d\u6587\u5b57\u4f53", labelStyle, 20, 172, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 168, 240, 220, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CHINESE_FONT_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u82f1\u6587\u5b57\u4f53", labelStyle, 20, 210, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 206, 240, 220, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ENGLISH_FONT_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u5b57\u4f53\u5927\u5c0f\uff08%\uff09", labelStyle, 20, 248, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 244, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_FONT_SIZE_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"Code Red \u95ea\u70c1\u5468\u671f\uff08\u6beb\u79d2\uff09", labelStyle, 20, 286, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 282, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CODERED_FLASH_MS_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"Code Red \u95ea\u70c1\u6b21\u6570", labelStyle, 20, 324, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 320, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CODERED_FLASH_COUNT_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"Code Red \u663e\u793a\u5c4f\u5e55", labelStyle, 20, 362, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 358, 240, 220, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CODERED_MONITOR_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u7f51\u5361\u9009\u62e9\u6a21\u5f0f", labelStyle, 20, 400, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 396, 240, 220, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ADAPTER_MODE_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u624b\u52a8\u7f51\u5361", labelStyle, 20, 438, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 434, 240, 260, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ADAPTER_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u9876\u90e8\u989c\u8272", labelStyle, 20, 476, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"", buttonStyle, 130, 472, 110, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TOP_COLOR_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"STATIC", L"", previewStyle, 255, 472, 40, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TOP_COLOR_PREVIEW)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u5e95\u90e8\u989c\u8272", labelStyle, 20, 514, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"", buttonStyle, 130, 510, 110, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BOTTOM_COLOR_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"STATIC", L"", previewStyle, 255, 510, 40, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BOTTOM_COLOR_PREVIEW)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u6587\u5b57\u989c\u8272", labelStyle, 20, 552, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"", buttonStyle, 130, 548, 110, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_COLOR_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"STATIC", L"", previewStyle, 255, 548, 40, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_COLOR_PREVIEW)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u63a8\u8350\u914d\u8272", labelStyle, 20, 590, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u62a4\u773c\u7eff", buttonStyle, 120, 586, 70, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PRESET_GREEN)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u6e05\u723d\u84dd", buttonStyle, 195, 586, 70, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PRESET_BLUE)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u6696\u6a59", buttonStyle, 270, 586, 55, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PRESET_WARM)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u6df1\u7070", buttonStyle, 330, 586, 55, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PRESET_DARK)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u63d0\u9192\u6587\u6848", labelStyle, 20, 624, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(
        L"EDIT",
        L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_LEFT | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL,
        20,
        650,
        370,
        95,
        hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_MESSAGE_EDIT)),
        g_app.instance,
        nullptr);

    CreateWindowW(L"BUTTON", L"\u4fdd\u5b58", buttonStyle, 20, 758, 90, 32, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SAVE_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u53d6\u6d88", buttonStyle, 120, 758, 90, 32, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CANCEL_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u7acb\u5373\u6d4b\u8bd5", buttonStyle, 300, 758, 90, 32, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEST_BUTTON)), g_app.instance, nullptr);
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

    const UINT codeRedFlashMs = GetDlgItemInt(hwnd, IDC_CODERED_FLASH_MS_EDIT, &translated, FALSE);
    if (!translated || codeRedFlashMs < 60 || codeRedFlashMs > 2000)
    {
        MessageBoxW(hwnd, L"Code Red \u95ea\u70c1\u5468\u671f\u9700\u8981\u5728 60 \u5230 2000 \u6beb\u79d2\u4e4b\u95f4\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    const UINT codeRedFlashCount = GetDlgItemInt(hwnd, IDC_CODERED_FLASH_COUNT_EDIT, &translated, FALSE);
    if (!translated || codeRedFlashCount < 1 || codeRedFlashCount > 100)
    {
        MessageBoxW(hwnd, L"Code Red \u95ea\u70c1\u6b21\u6570\u9700\u8981\u5728 1 \u5230 100 \u4e4b\u95f4\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    const UINT fontSizePercent = GetDlgItemInt(hwnd, IDC_FONT_SIZE_EDIT, &translated, FALSE);
    if (!translated || fontSizePercent < 50 || fontSizePercent > 300)
    {
        MessageBoxW(hwnd, L"\u5b57\u4f53\u5927\u5c0f\u767e\u5206\u6bd4\u9700\u8981\u5728 50 \u5230 300 \u4e4b\u95f4\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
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
    config.codeRedFlashCycleMs = static_cast<int>(codeRedFlashMs);
    config.codeRedFlashCount = static_cast<int>(codeRedFlashCount);
    config.fontSizePercent = static_cast<int>(fontSizePercent);
    config.message = message;
    config.textColor = config.textColor;

    HWND codeRedMonitorCombo = GetDlgItem(hwnd, IDC_CODERED_MONITOR_COMBO);
    const LRESULT codeRedMonitorIndex = codeRedMonitorCombo ? SendMessageW(codeRedMonitorCombo, CB_GETCURSEL, 0, 0) : CB_ERR;
    if (!codeRedMonitorCombo || codeRedMonitorIndex == CB_ERR)
    {
        MessageBoxW(hwnd, L"\u8bf7\u9009\u62e9 Code Red \u663e\u793a\u5c4f\u5e55\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }
    if (codeRedMonitorIndex <= 0)
    {
        config.codeRedMonitorId.clear();
    }
    else
    {
        const size_t monitorVectorIndex = static_cast<size_t>(codeRedMonitorIndex - 1);
        if (monitorVectorIndex >= g_app.discoveredMonitors.size())
        {
            MessageBoxW(hwnd, L"Code Red \u663e\u793a\u5c4f\u5e55\u9009\u62e9\u65e0\u6548\uff0c\u8bf7\u91cd\u8bd5\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
            return false;
        }
        config.codeRedMonitorId = g_app.discoveredMonitors[monitorVectorIndex].deviceName;
    }

    std::wstring textColorText(32, L'\0');
    const int textColorLength = GetDlgItemTextW(hwnd, IDC_TEXT_COLOR_BUTTON, textColorText.data(), static_cast<int>(textColorText.size()));
    textColorText.resize(std::max(textColorLength, 0));
    if (!ParseColor(textColorText, config.textColor))
    {
        MessageBoxW(hwnd, L"\u6587\u5b57\u989c\u8272\u65e0\u6548\uff0c\u8bf7\u91cd\u65b0\u9009\u62e9\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    HWND zhFontCombo = GetDlgItem(hwnd, IDC_CHINESE_FONT_COMBO);
    HWND enFontCombo = GetDlgItem(hwnd, IDC_ENGLISH_FONT_COMBO);
    const LRESULT zhFontIndex = zhFontCombo ? SendMessageW(zhFontCombo, CB_GETCURSEL, 0, 0) : CB_ERR;
    const LRESULT enFontIndex = enFontCombo ? SendMessageW(enFontCombo, CB_GETCURSEL, 0, 0) : CB_ERR;
    if (!zhFontCombo || !enFontCombo || zhFontIndex == CB_ERR || enFontIndex == CB_ERR)
    {
        MessageBoxW(hwnd, L"\u8bf7\u9009\u62e9\u4e2d\u82f1\u6587\u5b57\u4f53\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    wchar_t zhFontName[128]{};
    wchar_t enFontName[128]{};
    SendMessageW(zhFontCombo, CB_GETLBTEXT, zhFontIndex, reinterpret_cast<LPARAM>(zhFontName));
    SendMessageW(enFontCombo, CB_GETLBTEXT, enFontIndex, reinterpret_cast<LPARAM>(enFontName));
    config.chineseFontName = zhFontName;
    config.englishFontName = enFontName;
    if (!IsSupportedChineseFont(config.chineseFontName) || !IsSupportedEnglishFont(config.englishFontName))
    {
        MessageBoxW(hwnd, L"\u5f53\u524d\u5b57\u4f53\u4e0d\u5728\u652f\u6301\u5217\u8868\u4e2d\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }

    HWND modeCombo = GetDlgItem(hwnd, IDC_ADAPTER_MODE_COMBO);
    HWND adapterCombo = GetDlgItem(hwnd, IDC_ADAPTER_COMBO);
    const LRESULT modeIndex = modeCombo ? SendMessageW(modeCombo, CB_GETCURSEL, 0, 0) : 0;
    config.networkAutoSelect = (modeIndex != 1);
    config.manualAdapterId.clear();

    if (!config.networkAutoSelect)
    {
        if (!adapterCombo)
        {
            MessageBoxW(hwnd, L"\u624b\u52a8\u7f51\u5361\u9009\u62e9\u63a7\u4ef6\u4e0d\u53ef\u7528\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
            return false;
        }

        const LRESULT selectedAdapterItem = SendMessageW(adapterCombo, CB_GETCURSEL, 0, 0);
        if (selectedAdapterItem == CB_ERR)
        {
            MessageBoxW(hwnd, L"\u8bf7\u9009\u62e9\u4e00\u4e2a\u624b\u52a8\u7f51\u5361\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
            return false;
        }

        const LRESULT adapterData = SendMessageW(adapterCombo, CB_GETITEMDATA, selectedAdapterItem, 0);
        if (adapterData == CB_ERR || adapterData < 0 || static_cast<size_t>(adapterData) >= g_app.discoveredAdapters.size())
        {
            MessageBoxW(hwnd, L"\u624b\u52a8\u7f51\u5361\u9009\u62e9\u65e0\u6548\uff0c\u8bf7\u91cd\u8bd5\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
            return false;
        }
        config.manualAdapterId = g_app.discoveredAdapters[static_cast<size_t>(adapterData)].adapterId;
    }

    return true;
}

void ApplyConfigAndPersist(const ReminderConfig& config)
{
    g_app.config = config;
    SaveCurrentConfig();
    ResetScheduleAnchor();
    ReinitializeBroadcastSocket();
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
        RefreshDiscoveredAdaptersForUi();
        RefreshDiscoveredMonitors();
        CreateSettingsControls(hwnd);
        PopulateSettingsControls(hwnd, g_app.config);
        HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
        SetChildWindowFont(hwnd, font);
        return 0;
    }
    case WM_COMMAND:
    {
        auto* state = reinterpret_cast<SettingsWindowState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (LOWORD(wParam) == IDC_ADAPTER_MODE_COMBO && HIWORD(wParam) == CBN_SELCHANGE)
        {
            HWND modeCombo = GetDlgItem(hwnd, IDC_ADAPTER_MODE_COMBO);
            HWND adapterCombo = GetDlgItem(hwnd, IDC_ADAPTER_COMBO);
            const LRESULT modeIndex = modeCombo ? SendMessageW(modeCombo, CB_GETCURSEL, 0, 0) : 0;
            EnableWindow(adapterCombo, modeIndex == 1);
            return 0;
        }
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
        case IDC_TEXT_COLOR_BUTTON:
            if (ChooseConfigColor(hwnd, state->editingConfig.textColor))
            {
                SetDlgItemTextW(hwnd, IDC_TEXT_COLOR_BUTTON, ColorToHex(state->editingConfig.textColor).c_str());
                InvalidateRect(GetDlgItem(hwnd, IDC_TEXT_COLOR_PREVIEW), nullptr, TRUE);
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
            ShowReminderNow(false);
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
        if (!state || (drawItem->CtlID != IDC_TOP_COLOR_PREVIEW && drawItem->CtlID != IDC_BOTTOM_COLOR_PREVIEW && drawItem->CtlID != IDC_TEXT_COLOR_PREVIEW))
        {
            break;
        }

        COLORREF color = state->editingConfig.gradientBottom;
        if (drawItem->CtlID == IDC_TOP_COLOR_PREVIEW)
        {
            color = state->editingConfig.gradientTop;
        }
        else if (drawItem->CtlID == IDC_TEXT_COLOR_PREVIEW)
        {
            color = state->editingConfig.textColor;
        }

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
        920,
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
        SetTimer(hwnd, kBroadcastPollTimerId, kBroadcastPollMs, nullptr);
        SetTimer(hwnd, kWorkTimeTimerId, 1000, nullptr);
        CreateBroadcastWindow();
        PollWorkTimeTracking();
        return 0;
    case WM_TIMER:
        if (wParam == kScheduleTimerId)
        {
            HandleScheduleTick();
        }
        else if (wParam == kBroadcastPollTimerId)
        {
            PollCodeRedBroadcast();
        }
        else if (wParam == kWorkTimeTimerId)
        {
            PollWorkTimeTracking();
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
            ShowReminderNow(false);
            return 0;
        case IDM_TRAY_SEND_CODE_RED:
            TriggerCodeRed("tray_menu");
            SendCodeRedBroadcast();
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
    case WM_DISPLAYCHANGE:
        RepositionBroadcastWindow();
        return 0;
    case WM_DESTROY:
        KillTimer(hwnd, kScheduleTimerId);
        KillTimer(hwnd, kBroadcastPollTimerId);
        KillTimer(hwnd, kWorkTimeTimerId);
        DestroyOverlayWindows();
        RemoveTrayIcon();
        if (g_app.broadcastWindow && IsWindow(g_app.broadcastWindow))
        {
            DestroyWindow(g_app.broadcastWindow);
        }
        if (g_app.broadcastButtonFont)
        {
            DeleteObject(g_app.broadcastButtonFont);
            g_app.broadcastButtonFont = nullptr;
        }
        if (g_app.workTimeFont)
        {
            DeleteObject(g_app.workTimeFont);
            g_app.workTimeFont = nullptr;
        }
        CloseBroadcastSocket();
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

    WNDCLASSEXW broadcastClass{};
    broadcastClass.cbSize = sizeof(broadcastClass);
    broadcastClass.lpfnWndProc = BroadcastWndProc;
    broadcastClass.hInstance = instance;
    broadcastClass.lpszClassName = kBroadcastWindowClass;
    broadcastClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    broadcastClass.hIcon = g_app.appIcon;
    broadcastClass.hIconSm = g_app.appIcon;
    broadcastClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    const ATOM broadcastAtom = RegisterClassExW(&broadcastClass);

    return (mainAtom != 0 && overlayAtom != 0 && settingsAtom != 0 && broadcastAtom != 0) ? broadcastAtom : 0;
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
    wchar_t computerName[MAX_COMPUTERNAME_LENGTH + 1]{};
    DWORD computerNameSize = MAX_COMPUTERNAME_LENGTH + 1;
    GetComputerNameW(computerName, &computerNameSize);
    WriteLogLine("=== ReminderApp startup ===");
    WriteLogLine(std::string("HOST name=") + SanitizeLogText(WideToUtf8(computerName)));

    LoadConfig();
    g_app.activeVisual = {
        g_app.config.message,
        g_app.config.gradientTop,
        g_app.config.gradientBottom,
        g_app.config.textColor,
        g_app.config.chineseFontName,
        g_app.config.englishFontName,
        g_app.config.fontSizePercent };
    ResetScheduleAnchor();
    if (!InitBroadcastSocket())
    {
        WriteLogLine("SOCKET init_failed");
    }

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
