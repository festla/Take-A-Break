#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <mmsystem.h>
#include <commdlg.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <windowsx.h>
#include <d2d1.h>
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
#pragma comment(lib, "Winmm.lib")
#pragma comment(lib, "d2d1.lib")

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
constexpr int IDC_EFFECT_COMBO = 50029;

constexpr u_short kBroadcastPort = 41041;
constexpr int kBroadcastPollMs = 150;
constexpr wchar_t kCodeRedMessage[] = L"Code Red";
constexpr COLORREF kCodeRedTop = RGB(190, 20, 20);
constexpr COLORREF kCodeRedBottom = RGB(80, 0, 0);
constexpr char kCodeRedPacket[] = "REMINDERAPP_CODE_RED_V1";

enum class WeatherEffect
{
    None,
    Snow,
    Rain
};

struct SnowPhysicsConfig
{
    int columnWidth = 3;
    double spawnRatePerPixel = 0.11;
    double spawnRateMin = 28.0;
    double spawnRateMax = 150.0;
    size_t maxActiveSnowflakes = 900;
    float snowflakeMinSpeed = 30.0f;
    float snowflakeSpeedRange = 38.0f;
    float snowflakeMinGravity = 8.0f;
    float snowflakeGravityRange = 12.0f;
    float snowflakeDriftMin = -5.0f;
    float snowflakeDriftMax = 5.0f;
    int snowflakeMinRadius = 2;
    int snowflakeRadiusRange = 3;
    int bottomRelaxSlope = 2;
    int textRelaxSlope = 4;
    int textStaticFrictionSlope = 7;
    int textFlowDepthThreshold = 6;
    int chunkReleaseTrigger = 12;
    int chunkReleaseMinDepth = 9;
    int chunkReleaseMinColumns = 3;
    int chunkReleaseMax = 10;
    int chunkMinWeight = 4;
    int chunkMaxWeight = 7;
    int chunkCooldownFrames = 36;
    int chunkCooldownJitter = 22;
    float chunkReleaseRandomness = 4.0f;
    float chunkInitialSpeed = 86.0f;
    float chunkSpeedFactor = 4.0f;
    float chunkGravity = 260.0f;
    float chunkMaxSpeed = 420.0f;
    float chunkDriftBase = 0.45f;
    float chunkDriftJitter = 0.20f;
    float chunkDriftDamping = 0.985f;
    float textInstabilityDecay = 0.22f;
    float textInstabilityCenterGain = 0.14f;
    float textInstabilitySideGain = 0.05f;
    float textInstabilityChunkGain = 0.10f;
    float textLoosenessGrow = 0.24f;
    float textLoosenessDecay = 0.10f;
    float textFractureGrow = 0.18f;
    float textFractureDecay = 0.08f;
    float textLoosenessThreshold = 1.4f;
    float textFractureThreshold = 1.1f;
};

constexpr SnowPhysicsConfig kSnowPhysics{};

struct ReminderConfig
{
    int intervalMinutes = 15;
    int animationDurationMs = 6000;
    int fadeCycles = 3;
    int peakHoldMs = 350;
    int codeRedFlashCycleMs = 60;
    int codeRedFlashCount = 6;
    int fontSizePercent = 100;
    COLORREF gradientTop = RGB(74, 145, 226);
    COLORREF gradientBottom = RGB(27, 67, 120);
    COLORREF textColor = RGB(255, 255, 255);
    std::wstring chineseFontName = L"Microsoft YaHei";
    std::wstring englishFontName = L"Times New Roman";
    std::wstring message = L"\u8d77\u8eab\u6d3b\u52a8\u4e00\u4e0b\n\u6d3b\u52a8\u80a9\u9888\uff0c\u559d\u70b9\u6c34\uff0c\u770b\u5411\u8fdc\u5904";
    std::wstring codeRedMonitorId;
    bool networkAutoSelect = true;
    std::wstring manualAdapterId;
    WeatherEffect weatherEffect = WeatherEffect::Rain;
};

struct OverlayWindowData
{
    enum class SnowflakeState
    {
        Falling,
        Sliding
    };

    enum class SnowflakeSource
    {
        Sky,
        TextSlide
    };

    struct Snowflake
    {
        struct ChunkLobe
        {
            float offsetX = 0.0f;
            float offsetY = 0.0f;
            float radiusX = 4.0f;
            float radiusY = 3.0f;
            float opacity = 1.0f;
        };

        float x = 0.0f;
        float y = 0.0f;
        float speed = 0.0f;
        float accelerationY = 0.0f;
        float drift = 0.0f;
        int radius = 2;
        int weight = 1;
        float alpha = 1.0f;
        float rotation = 0.0f;
        float angularVelocity = 0.0f;
        bool ignoreTextSurface = false;
        int textIgnoreFrames = 0;
        float textIgnoreUntilY = -1.0f;
        std::vector<int> profile;
        std::vector<ChunkLobe> lobes;
        SnowflakeState state = SnowflakeState::Falling;
        SnowflakeSource source = SnowflakeSource::Sky;
    };

    struct RainDrop
    {
        float x = 0.0f;
        float y = 0.0f;
        float vx = 0.0f;
        float vy = 0.0f;
        float length = 10.0f;
        int weight = 1;
        float alpha = 0.8f;
        bool ignoreTextSurface = false;
        float textIgnoreUntilY = -1.0f;
        bool fromFlow = false;
        std::vector<int> profile;
    };

    std::wstring message;
    COLORREF gradientTop;
    COLORREF gradientBottom;
    COLORREF textColor;
    std::wstring chineseFontName;
    std::wstring englishFontName;
    int fontSizePercent;
    bool snowEnabled = false;
    bool rainEnabled = false;
    int snowColumnWidth = kSnowPhysics.columnWidth;
    uint32_t snowSeed = 0;
    ULONGLONG lastSnowUpdateTick = 0;
    double snowSpawnAccumulator = 0.0;
    bool snowTextSurfaceReady = false;
    int snowSurfaceWidth = 0;
    int snowSurfaceHeight = 0;
    std::vector<int> snowBottomDepth;
    std::vector<int> snowTextDepth;
    std::vector<int> snowTextTop;
    std::vector<int> snowTextBottom;
    std::vector<int> snowTextCapacity;
    std::vector<int> snowTextSegment;
    std::vector<int> snowTextAvalancheCooldown;
    std::vector<std::vector<int>> snowTextLayerDepth;
    std::vector<std::vector<int>> snowTextLayerTop;
    std::vector<std::vector<int>> snowTextLayerBottom;
    std::vector<std::vector<int>> snowTextLayerCapacity;
    std::vector<std::vector<int>> snowTextLayerReleaseCooldown;
    std::vector<std::vector<float>> snowTextLayerInstability;
    std::vector<std::vector<float>> snowTextLayerLooseness;
    std::vector<std::vector<float>> snowTextLayerFracture;
    std::vector<Snowflake> snowflakes;
    std::vector<int> rainBottomDepth;
    std::vector<std::vector<int>> rainTextLayerDepth;
    std::vector<std::vector<int>> rainTextLayerFlowCooldown;
    std::vector<RainDrop> rainDrops;
};

struct ReminderVisual
{
    std::wstring message;
    COLORREF gradientTop = RGB(74, 145, 226);
    COLORREF gradientBottom = RGB(27, 67, 120);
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
    bool overlayStartEscapeDown = false;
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
    bool highResolutionTimerEnabled = false;
    ID2D1Factory* d2dFactory = nullptr;
    ID2D1DCRenderTarget* snowRenderTarget = nullptr;
    ID2D1SolidColorBrush* snowBrush = nullptr;
    ID2D1SolidColorBrush* flakeBrush = nullptr;
    ID2D1SolidColorBrush* rainBrush = nullptr;
    ID2D1SolidColorBrush* rainDropBrush = nullptr;
    COLORREF customColors[16]{};
} g_app;

std::wstring ColorToHex(COLORREF color);
std::wstring WeatherEffectToString(WeatherEffect effect);

template <typename T>
void SafeRelease(T*& ptr)
{
    if (ptr)
    {
        ptr->Release();
        ptr = nullptr;
    }
}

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
        << " weather_effect=" << SanitizeLogText(WideToUtf8(WeatherEffectToString(g_app.config.weatherEffect)))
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

std::wstring WeatherEffectToString(WeatherEffect effect)
{
    switch (effect)
    {
    case WeatherEffect::Snow:
        return L"snow";
    case WeatherEffect::Rain:
        return L"rain";
    default:
        return L"none";
    }
}

WeatherEffect ParseWeatherEffect(const std::wstring& value)
{
    const std::wstring lowered = Trim(value);
    if (lowered == L"snow")
    {
        return WeatherEffect::Snow;
    }
    if (lowered == L"rain")
    {
        return WeatherEffect::Rain;
    }
    return WeatherEffect::None;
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
        L"[weather]\n"
        L"effect=rain\n"
        L"\n"
        L"[display]\n"
        L"top_color=#4A91E2\n"
        L"bottom_color=#1B4378\n"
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
            else if (section == L"weather" && key == L"effect")
            {
                config.weatherEffect = ParseWeatherEffect(value);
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
        << L"[weather]\n"
        << L"effect=" << WeatherEffectToString(config.weatherEffect) << L"\n\n"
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

RECT GetOverlayTextRect(const RECT& rect)
{
    RECT textRect{
        rect.left + (rect.right - rect.left) / 10,
        rect.top + (rect.bottom - rect.top) / 4,
        rect.right - (rect.right - rect.left) / 10,
        rect.bottom - (rect.bottom - rect.top) / 4
    };
    return textRect;
}

float NextSnowRandom(OverlayWindowData* data)
{
    data->snowSeed = data->snowSeed * 1664525u + 1013904223u;
    return static_cast<float>(data->snowSeed & 0x00FFFFFFu) / static_cast<float>(0x01000000u);
}

void AddSnowDepthSpread(std::vector<int>& depths, const std::vector<int>* surfaceMask, int centerColumn, int amount, bool wideSpread)
{
    if (depths.empty() || amount <= 0)
    {
        return;
    }

    std::vector<int> candidateColumns;
    candidateColumns.reserve(wideSpread ? 5 : 3);
    for (int offset = (wideSpread ? -2 : -1); offset <= (wideSpread ? 2 : 1); ++offset)
    {
        const int column = centerColumn + offset;
        if (column < 0 || column >= static_cast<int>(depths.size()))
        {
            continue;
        }
        if (surfaceMask && ((*surfaceMask)[static_cast<size_t>(column)] < 0))
        {
            continue;
        }
        candidateColumns.push_back(column);
    }

    if (candidateColumns.empty())
    {
        return;
    }

    static const int kWidePriority[] = { 0, -1, 1, -2, 2 };
    static const int kNarrowPriority[] = { 0, -1, 1 };
    const int* priority = wideSpread ? kWidePriority : kNarrowPriority;
    const int priorityCount = wideSpread ? 5 : 3;

    int remaining = amount;
    while (remaining > 0)
    {
        bool placed = false;
        for (int i = 0; i < priorityCount && remaining > 0; ++i)
        {
            const int column = centerColumn + priority[i];
            if (column < 0 || column >= static_cast<int>(depths.size()))
            {
                continue;
            }
            if (surfaceMask && ((*surfaceMask)[static_cast<size_t>(column)] < 0))
            {
                continue;
            }
            ++depths[static_cast<size_t>(column)];
            --remaining;
            placed = true;
        }
        if (!placed)
        {
            break;
        }
    }
}

void AddSoftSnowToTextLayer(std::vector<int>& depths, const std::vector<int>& supportMask, int centerColumn, int amount)
{
    if (depths.empty() || supportMask.empty() || amount <= 0)
    {
        return;
    }

    static const int offsets[] = { 0, -1, 1, -2, 2, -3, 3 };
    static const float weights[] = { 1.00f, 0.82f, 0.82f, 0.48f, 0.48f, 0.20f, 0.20f };
    float remaining = static_cast<float>(amount);

    for (size_t i = 0; i < std::size(offsets); ++i)
    {
        const int column = centerColumn + offsets[i];
        if (column < 0 || column >= static_cast<int>(depths.size()))
        {
            continue;
        }
        if (supportMask[static_cast<size_t>(column)] < 0)
        {
            continue;
        }

        int deposit = static_cast<int>(std::floor(weights[i] * static_cast<float>(amount) * 0.55f));
        if (offsets[i] == 0)
        {
            deposit = std::max(1, deposit);
        }
        deposit = std::min(deposit, static_cast<int>(std::ceil(remaining)));
        if (deposit <= 0)
        {
            continue;
        }
        depths[static_cast<size_t>(column)] += deposit;
        remaining -= static_cast<float>(deposit);
        if (remaining <= 0.0f)
        {
            break;
        }
    }

    while (remaining > 0.0f)
    {
        bool placed = false;
        for (int offset : offsets)
        {
            const int column = centerColumn + offset;
            if (column < 0 || column >= static_cast<int>(depths.size()))
            {
                continue;
            }
            if (supportMask[static_cast<size_t>(column)] < 0)
            {
                continue;
            }
            ++depths[static_cast<size_t>(column)];
            remaining -= 1.0f;
            placed = true;
            if (remaining <= 0.0f)
            {
                break;
            }
        }
        if (!placed)
        {
            break;
        }
    }
}

void RelaxSnowDepths(std::vector<int>& depths, int maxStepDifference, bool flattenEdges)
{
    if (depths.size() < 2)
    {
        return;
    }

    const int passCount = flattenEdges ? 2 : 1;
    for (int pass = 0; pass < passCount; ++pass)
    {
        bool changed = false;
        for (size_t i = 1; i < depths.size(); ++i)
        {
            if (depths[i] > depths[i - 1] + maxStepDifference)
            {
                --depths[i];
                ++depths[i - 1];
                changed = true;
            }
            else if (depths[i - 1] > depths[i] + maxStepDifference)
            {
                --depths[i - 1];
                ++depths[i];
                changed = true;
            }
        }
        if (flattenEdges && depths.size() >= 2)
        {
            if (depths.front() > depths[1] + 1)
            {
                --depths.front();
                ++depths[1];
                changed = true;
            }
            if (depths.back() > depths[depths.size() - 2] + 1)
            {
                --depths.back();
                ++depths[depths.size() - 2];
                changed = true;
            }
        }
        if (!changed)
        {
            break;
        }
    }
}

void RelaxTextSnowDepths(std::vector<int>& depths, const std::vector<int>& supportMask, std::vector<float>* instability)
{
    if (depths.size() < 2 || supportMask.size() != depths.size())
    {
        return;
    }

    for (int pass = 0; pass < 2; ++pass)
    {
        bool changed = false;
        for (size_t i = 1; i < depths.size(); ++i)
        {
            if (supportMask[i - 1] < 0 || supportMask[i] < 0)
            {
                continue;
            }

            const int diff = depths[i] - depths[i - 1];
            const int absDiff = std::abs(diff);
            const int localMinDepth = std::min(depths[i], depths[i - 1]);
            const int frictionSlope =
                kSnowPhysics.textStaticFrictionSlope + std::min(3, std::max(0, localMinDepth - kSnowPhysics.textFlowDepthThreshold) / 4);

            if (absDiff <= frictionSlope)
            {
                continue;
            }

            const size_t donor = (diff > 0) ? i : (i - 1);
            const size_t receiver = (diff > 0) ? (i - 1) : i;
            const int available = std::max(0, depths[donor] - kSnowPhysics.textFlowDepthThreshold);
            if (available <= 0)
            {
                continue;
            }

            const int moveAmount = std::min(2, std::min(available, std::max(1, (absDiff - frictionSlope) / 2)));
            if (moveAmount <= 0)
            {
                continue;
            }

            depths[donor] -= moveAmount;
            depths[receiver] += moveAmount;
            if (instability && instability->size() == depths.size())
            {
                (*instability)[donor] = std::max(0.0f, (*instability)[donor] - 0.18f * static_cast<float>(moveAmount));
                (*instability)[receiver] += 0.05f * static_cast<float>(moveAmount);
            }
            changed = true;
        }

        if (!changed)
        {
            break;
        }
    }
}

std::vector<int> BuildSnowChunkProfile(int mass)
{
    const int columnCount = std::clamp(3 + mass / 3, 3, 7) | 1;
    std::vector<int> profile(static_cast<size_t>(columnCount), 0);
    const int center = columnCount / 2;
    int remaining = std::max(3, mass);
    while (remaining > 0)
    {
        for (int offset = 0; offset <= center && remaining > 0; ++offset)
        {
            const int left = center - offset;
            const int right = center + offset;
            ++profile[static_cast<size_t>(left)];
            --remaining;
            if (remaining > 0 && right != left)
            {
                ++profile[static_cast<size_t>(right)];
                --remaining;
            }
        }
    }
    return profile;
}

std::vector<OverlayWindowData::Snowflake::ChunkLobe> BuildSnowChunkLobes(OverlayWindowData* data, int mass)
{
    std::vector<OverlayWindowData::Snowflake::ChunkLobe> lobes;
    const int lobeCount = std::clamp(2 + mass / 2, 3, 6);
    lobes.reserve(static_cast<size_t>(lobeCount));

    const float spread = 3.4f + static_cast<float>(mass) * 0.85f;
    for (int i = 0; i < lobeCount; ++i)
    {
        const float t = (lobeCount == 1) ? 0.5f : static_cast<float>(i) / static_cast<float>(lobeCount - 1);
        OverlayWindowData::Snowflake::ChunkLobe lobe{};
        lobe.offsetX = (t - 0.5f) * spread + (NextSnowRandom(data) - 0.5f) * 1.6f;
        lobe.offsetY = -(NextSnowRandom(data) * 1.8f) - std::sin(t * 3.1415926f) * (0.8f + mass * 0.12f);
        lobe.radiusX = 2.8f + NextSnowRandom(data) * (1.8f + mass * 0.16f);
        lobe.radiusY = 2.2f + NextSnowRandom(data) * (1.4f + mass * 0.12f);
        lobe.opacity = 0.72f + NextSnowRandom(data) * 0.18f;
        lobes.push_back(lobe);
    }

    OverlayWindowData::Snowflake::ChunkLobe crown{};
    crown.offsetX = (NextSnowRandom(data) - 0.5f) * 1.6f;
    crown.offsetY = -(2.0f + NextSnowRandom(data) * (1.2f + mass * 0.18f));
    crown.radiusX = 3.0f + NextSnowRandom(data) * (1.6f + mass * 0.14f);
    crown.radiusY = 2.4f + NextSnowRandom(data) * (1.2f + mass * 0.10f);
    crown.opacity = 0.85f;
    lobes.push_back(crown);

    return lobes;
}

float SmoothedSnowDepth(const std::vector<int>& values, int index)
{
    if (values.empty())
    {
        return 0.0f;
    }

    const int i0 = std::max(0, index - 2);
    const int i1 = std::max(0, index - 1);
    const int i2 = index;
    const int i3 = std::min(static_cast<int>(values.size()) - 1, index + 1);
    const int i4 = std::min(static_cast<int>(values.size()) - 1, index + 2);
    const float weighted =
        static_cast<float>(values[static_cast<size_t>(i0)]) * 0.10f +
        static_cast<float>(values[static_cast<size_t>(i1)]) * 0.22f +
        static_cast<float>(values[static_cast<size_t>(i2)]) * 0.36f +
        static_cast<float>(values[static_cast<size_t>(i3)]) * 0.22f +
        static_cast<float>(values[static_cast<size_t>(i4)]) * 0.10f;
    return weighted;
}

void AddSmoothCurveToSink(ID2D1GeometrySink* sink, const std::vector<D2D1_POINT_2F>& points)
{
    if (!sink || points.size() < 2)
    {
        return;
    }

    if (points.size() == 2)
    {
        sink->AddLine(points[1]);
        return;
    }

    for (size_t i = 0; i + 1 < points.size(); ++i)
    {
        const D2D1_POINT_2F& p0 = (i == 0) ? points[i] : points[i - 1];
        const D2D1_POINT_2F& p1 = points[i];
        const D2D1_POINT_2F& p2 = points[i + 1];
        const D2D1_POINT_2F& p3 = (i + 2 < points.size()) ? points[i + 2] : points[i + 1];

        const D2D1_BEZIER_SEGMENT bezier{
            D2D1::Point2F(
                p1.x + (p2.x - p0.x) / 6.0f,
                p1.y + (p2.y - p0.y) / 6.0f),
            D2D1::Point2F(
                p2.x - (p3.x - p1.x) / 6.0f,
                p2.y - (p3.y - p1.y) / 6.0f),
            p2
        };
        sink->AddBezier(bezier);
    }
}

void SpawnTextSnowChunk(OverlayWindowData* data, size_t layer, int releaseColumn, int weight, bool releaseLeft)
{
    if (!data || layer >= data->snowTextLayerTop.size() || weight <= 0)
    {
        return;
    }

    const auto& layerTop = data->snowTextLayerTop[layer];
    const auto& layerBottom = data->snowTextLayerBottom[layer];
    if (releaseColumn < 0 || releaseColumn >= static_cast<int>(layerTop.size()))
    {
        return;
    }
    if (layerTop[static_cast<size_t>(releaseColumn)] < 0 || layerBottom[static_cast<size_t>(releaseColumn)] < 0)
    {
        return;
    }

    OverlayWindowData::Snowflake flake{};
    flake.profile = BuildSnowChunkProfile(weight);
    flake.lobes = BuildSnowChunkLobes(data, weight);
    int totalWeight = 0;
    for (int value : flake.profile)
    {
        totalWeight += value;
    }
    const float columnCenterX = static_cast<float>(releaseColumn * data->snowColumnWidth + (data->snowColumnWidth / 2));
    const float sideBias = releaseLeft ? -3.2f : 3.2f;
    flake.x = columnCenterX + sideBias;
    flake.y = static_cast<float>(layerTop[static_cast<size_t>(releaseColumn)] - std::max(2, totalWeight / 2));
    flake.speed = kSnowPhysics.chunkInitialSpeed + static_cast<float>(totalWeight) * kSnowPhysics.chunkSpeedFactor;
    flake.accelerationY = kSnowPhysics.chunkGravity;
    flake.drift = (releaseLeft ? -kSnowPhysics.chunkDriftBase : kSnowPhysics.chunkDriftBase) +
        (NextSnowRandom(data) - 0.5f) * kSnowPhysics.chunkDriftJitter;
    flake.radius = std::clamp(4 + totalWeight / 2, 6, 14);
    flake.weight = totalWeight;
    flake.alpha = 0.98f;
    flake.rotation = (NextSnowRandom(data) - 0.5f) * 0.18f;
    flake.angularVelocity = (releaseLeft ? -1.0f : 1.0f) * (0.10f + NextSnowRandom(data) * 0.18f);
    flake.ignoreTextSurface = true;
    flake.textIgnoreFrames = 0;
    flake.textIgnoreUntilY = static_cast<float>(layerBottom[static_cast<size_t>(releaseColumn)] + 3);
    flake.state = OverlayWindowData::SnowflakeState::Sliding;
    flake.source = OverlayWindowData::SnowflakeSource::TextSlide;
    data->snowflakes.push_back(flake);
}

void ReleaseTextSnowAvalanches(OverlayWindowData* data)
{
    if (!data || data->snowTextLayerDepth.empty())
    {
        return;
    }

    for (size_t layer = 0; layer < data->snowTextLayerDepth.size(); ++layer)
    {
        auto& layerTop = data->snowTextLayerTop[layer];
        auto& layerBottom = data->snowTextLayerBottom[layer];
        auto& layerDepth = data->snowTextLayerDepth[layer];
        auto& layerCooldown = data->snowTextLayerReleaseCooldown[layer];
        auto& layerInstability = data->snowTextLayerInstability[layer];
        auto& layerLooseness = data->snowTextLayerLooseness[layer];
        auto& layerFracture = data->snowTextLayerFracture[layer];

        for (size_t start = 0; start < layerDepth.size();)
        {
            if (layerTop[start] < 0)
            {
                ++start;
                continue;
            }

            size_t end = start;
            while (end + 1 < layerTop.size() && layerTop[end + 1] >= 0)
            {
                ++end;
            }

            int depthSum = 0;
            int maxDepthInRun = 0;
            for (size_t column = start; column <= end; ++column)
            {
                depthSum += layerDepth[column];
                maxDepthInRun = std::max(maxDepthInRun, layerDepth[column]);
            }

            const int runLength = static_cast<int>(end - start + 1);
            const int averageDepth = (runLength > 0) ? (depthSum / runLength) : 0;
            const int edgeSpan = std::min(4, runLength);
            const auto computeEdgeMass = [&](bool left) -> int
            {
                int edgeMass = 0;
                int thickColumns = 0;
                for (int i = 0; i < edgeSpan; ++i)
                {
                    const size_t index = left ? (start + i) : (end - i);
                    if (layerCooldown[index] > 0)
                    {
                        continue;
                    }
                    if (layerDepth[index] >= kSnowPhysics.chunkReleaseMinDepth)
                    {
                        ++thickColumns;
                    }
                    edgeMass += std::max(0, layerDepth[index] - std::max(2, averageDepth));
                }
                return (thickColumns >= kSnowPhysics.chunkReleaseMinColumns) ? edgeMass : 0;
            };

            const int leftEdgeMass = computeEdgeMass(true);
            const int rightEdgeMass = computeEdgeMass(false);
            const int releaseTrigger = kSnowPhysics.chunkReleaseTrigger;
            float runInstability = 0.0f;
            for (size_t column = start; column <= end; ++column)
            {
                runInstability = std::max(runInstability, layerInstability[column]);
            }

            if (maxDepthInRun < kSnowPhysics.chunkReleaseMinDepth)
            {
                start = end + 1;
                continue;
            }

            const bool releaseLeft = leftEdgeMass >= rightEdgeMass;
            const size_t edgeColumn = releaseLeft ? start : end;
            if (layerBottom[edgeColumn] >= 0)
            {
                const int dominantEdgeMass = std::max(leftEdgeMass, rightEdgeMass);
                const float instabilityScore =
                    static_cast<float>(std::max(0, dominantEdgeMass - releaseTrigger)) * 0.55f +
                    static_cast<float>(std::max(0, maxDepthInRun - kSnowPhysics.chunkReleaseMinDepth)) * 0.45f +
                    runInstability +
                    (NextSnowRandom(data) - 0.5f) * kSnowPhysics.chunkReleaseRandomness;
                const float requiredInstability =
                    4.2f + NextSnowRandom(data) * 3.2f + static_cast<float>(std::max(0, releaseTrigger - dominantEdgeMass)) * 0.18f;
                if (dominantEdgeMass < releaseTrigger || instabilityScore < requiredInstability)
                {
                    const int affectLeft = releaseLeft ? static_cast<int>(start) : std::max(static_cast<int>(start), static_cast<int>(end) - edgeSpan + 1);
                    const int affectRight = releaseLeft ? std::min(static_cast<int>(end), static_cast<int>(start) + edgeSpan - 1) : static_cast<int>(end);
                    for (int column = affectLeft; column <= affectRight; ++column)
                    {
                        layerLooseness[static_cast<size_t>(column)] +=
                            std::max(0.0f, instabilityScore) * 0.03f * kSnowPhysics.textLoosenessGrow;
                        if (layerLooseness[static_cast<size_t>(column)] > kSnowPhysics.textLoosenessThreshold * 0.5f)
                        {
                            layerFracture[static_cast<size_t>(column)] +=
                                std::max(0.0f, instabilityScore - 1.0f) * 0.018f * kSnowPhysics.textFractureGrow;
                        }
                    }
                    start = end + 1;
                    continue;
                }

                const int affectLeft = releaseLeft ? static_cast<int>(start) : std::max(static_cast<int>(start), static_cast<int>(end) - edgeSpan + 1);
                const int affectRight = releaseLeft ? std::min(static_cast<int>(end), static_cast<int>(start) + edgeSpan - 1) : static_cast<int>(end);
                float loosenessPeak = 0.0f;
                float fracturePeak = 0.0f;
                for (int column = affectLeft; column <= affectRight; ++column)
                {
                    layerLooseness[static_cast<size_t>(column)] += instabilityScore * 0.05f * kSnowPhysics.textLoosenessGrow;
                    layerFracture[static_cast<size_t>(column)] += instabilityScore * 0.03f * kSnowPhysics.textFractureGrow;
                    loosenessPeak = std::max(loosenessPeak, layerLooseness[static_cast<size_t>(column)]);
                    fracturePeak = std::max(fracturePeak, layerFracture[static_cast<size_t>(column)]);
                }
                if (loosenessPeak < kSnowPhysics.textLoosenessThreshold ||
                    fracturePeak < kSnowPhysics.textFractureThreshold)
                {
                    start = end + 1;
                    continue;
                }

                const int releaseBudget = std::min(
                    dominantEdgeMass + std::max(0, static_cast<int>(instabilityScore * 0.6f)),
                    kSnowPhysics.chunkReleaseMax + 4);
                const int desiredChunkWeight = std::clamp(
                    releaseBudget / 2,
                    kSnowPhysics.chunkMinWeight,
                    kSnowPhysics.chunkMaxWeight);
                int extractedWeight = 0;
                for (size_t column = start; column <= end && extractedWeight < desiredChunkWeight; ++column)
                {
                    const size_t sourceColumn = releaseLeft ? (end - (column - start)) : column;
                    const int keepDepth = std::max(4, averageDepth);
                    while (extractedWeight < desiredChunkWeight && layerDepth[sourceColumn] > keepDepth)
                    {
                        --layerDepth[sourceColumn];
                        ++extractedWeight;
                    }
                }

                if (extractedWeight >= kSnowPhysics.chunkMinWeight)
                {
                    SpawnTextSnowChunk(data, layer, static_cast<int>(edgeColumn), extractedWeight, releaseLeft);
                    const int cooldownLeft = std::max(static_cast<int>(start), static_cast<int>(edgeColumn) - edgeSpan - 1);
                    const int cooldownRight = std::min(static_cast<int>(end), static_cast<int>(edgeColumn) + edgeSpan + 1);
                    for (int cooldownColumn = cooldownLeft; cooldownColumn <= cooldownRight; ++cooldownColumn)
                    {
                        layerCooldown[static_cast<size_t>(cooldownColumn)] =
                            std::max(
                                layerCooldown[static_cast<size_t>(cooldownColumn)],
                                kSnowPhysics.chunkCooldownFrames +
                                static_cast<int>(NextSnowRandom(data) * static_cast<float>(kSnowPhysics.chunkCooldownJitter)));
                        layerInstability[static_cast<size_t>(cooldownColumn)] *= 0.35f;
                        layerLooseness[static_cast<size_t>(cooldownColumn)] *= 0.25f;
                        layerFracture[static_cast<size_t>(cooldownColumn)] *= 0.18f;
                    }
                }
                else
                {
                    for (size_t column = start; column <= end && extractedWeight > 0; ++column)
                    {
                        const size_t restoreColumn = releaseLeft ? column : (end - (column - start));
                        ++layerDepth[restoreColumn];
                        --extractedWeight;
                    }
                }
            }

            start = end + 1;
        }
    }
}

void EnableSnowEffectForOverlay(HWND overlay)
{
    auto* data = reinterpret_cast<OverlayWindowData*>(GetWindowLongPtrW(overlay, GWLP_USERDATA));
    if (!data)
    {
        return;
    }

    RECT rect{};
    GetClientRect(overlay, &rect);
    data->snowEnabled = true;
    data->rainEnabled = false;
    data->snowSeed = static_cast<uint32_t>(GetTickCount()) ^ static_cast<uint32_t>(reinterpret_cast<uintptr_t>(overlay));
    data->lastSnowUpdateTick = GetTickCount64();
    data->snowSpawnAccumulator = 0.0;
    const int width = std::max(1, static_cast<int>(rect.right - rect.left));
    const int height = std::max(1, static_cast<int>(rect.bottom - rect.top));
    data->snowTextSurfaceReady = false;
    data->snowSurfaceWidth = width;
    data->snowSurfaceHeight = height;
    const int columnCount = std::max(1, (width + data->snowColumnWidth - 1) / data->snowColumnWidth);
    data->snowBottomDepth.assign(static_cast<size_t>(columnCount), 0);
    data->snowTextDepth.assign(static_cast<size_t>(columnCount), 0);
    data->snowTextTop.assign(static_cast<size_t>(columnCount), -1);
    data->snowTextBottom.assign(static_cast<size_t>(columnCount), -1);
    data->snowTextCapacity.assign(static_cast<size_t>(columnCount), 0);
    data->snowTextSegment.assign(static_cast<size_t>(columnCount), -1);
    data->snowTextAvalancheCooldown.assign(static_cast<size_t>(columnCount), 0);
    data->snowTextLayerDepth.clear();
    data->snowTextLayerTop.clear();
    data->snowTextLayerBottom.clear();
    data->snowTextLayerCapacity.clear();
    data->snowTextLayerReleaseCooldown.clear();
    data->snowTextLayerInstability.clear();
    data->snowTextLayerLooseness.clear();
    data->snowTextLayerFracture.clear();
    data->snowflakes.clear();
    data->rainBottomDepth.clear();
    data->rainTextLayerDepth.clear();
    data->rainTextLayerFlowCooldown.clear();
    data->rainDrops.clear();
}

void EnableSnowEffectForCurrentOverlays()
{
    for (HWND overlay : g_app.overlays)
    {
        EnableSnowEffectForOverlay(overlay);
    }
}

void EnableRainEffectForOverlay(HWND overlay)
{
    auto* data = reinterpret_cast<OverlayWindowData*>(GetWindowLongPtrW(overlay, GWLP_USERDATA));
    if (!data)
    {
        return;
    }

    RECT rect{};
    GetClientRect(overlay, &rect);
    data->rainEnabled = true;
    data->snowEnabled = false;
    data->snowSeed = static_cast<uint32_t>(GetTickCount()) ^ static_cast<uint32_t>(reinterpret_cast<uintptr_t>(overlay)) ^ 0x51A7D321u;
    data->lastSnowUpdateTick = GetTickCount64();
    data->snowSpawnAccumulator = 0.0;
    const int width = std::max(1, static_cast<int>(rect.right - rect.left));
    const int height = std::max(1, static_cast<int>(rect.bottom - rect.top));
    data->snowTextSurfaceReady = false;
    data->snowSurfaceWidth = width;
    data->snowSurfaceHeight = height;
    const int columnCount = std::max(1, (width + data->snowColumnWidth - 1) / data->snowColumnWidth);
    data->rainBottomDepth.assign(static_cast<size_t>(columnCount), 0);
    data->rainTextLayerDepth.clear();
    data->rainTextLayerFlowCooldown.clear();
    data->rainDrops.clear();
    data->snowflakes.clear();
}

void EnableRainEffectForCurrentOverlays()
{
    for (HWND overlay : g_app.overlays)
    {
        EnableRainEffectForOverlay(overlay);
    }
}

void UpdateSnowForOverlay(HWND overlay)
{
    auto* data = reinterpret_cast<OverlayWindowData*>(GetWindowLongPtrW(overlay, GWLP_USERDATA));
    if (!data || !data->snowEnabled)
    {
        return;
    }

    RECT rect{};
    GetClientRect(overlay, &rect);
    const int width = std::max(1, static_cast<int>(rect.right - rect.left));
    const int height = std::max(1, static_cast<int>(rect.bottom - rect.top));
    const int columnCount = std::max(1, (width + data->snowColumnWidth - 1) / data->snowColumnWidth);
    const ULONGLONG nowTick = GetTickCount64();
    double deltaSeconds = 1.0 / 60.0;
    if (data->lastSnowUpdateTick != 0 && nowTick > data->lastSnowUpdateTick)
    {
        deltaSeconds = static_cast<double>(nowTick - data->lastSnowUpdateTick) / 1000.0;
    }
    data->lastSnowUpdateTick = nowTick;
    deltaSeconds = std::clamp(deltaSeconds, 1.0 / 240.0, 0.05);

    if (static_cast<int>(data->snowBottomDepth.size()) != columnCount)
    {
        data->snowBottomDepth.assign(static_cast<size_t>(columnCount), 0);
        data->snowTextDepth.assign(static_cast<size_t>(columnCount), 0);
        data->snowTextTop.assign(static_cast<size_t>(columnCount), -1);
        data->snowTextBottom.assign(static_cast<size_t>(columnCount), -1);
        data->snowTextCapacity.assign(static_cast<size_t>(columnCount), 0);
        data->snowTextSegment.assign(static_cast<size_t>(columnCount), -1);
        data->snowTextAvalancheCooldown.assign(static_cast<size_t>(columnCount), 0);
        data->snowTextLayerDepth.clear();
        data->snowTextLayerTop.clear();
        data->snowTextLayerBottom.clear();
        data->snowTextLayerCapacity.clear();
        data->snowTextLayerReleaseCooldown.clear();
        data->snowTextLayerInstability.clear();
        data->snowTextLayerLooseness.clear();
        data->snowTextLayerFracture.clear();
        data->snowflakes.clear();
        data->snowSpawnAccumulator = 0.0;
        data->snowTextSurfaceReady = false;
        data->snowSurfaceWidth = width;
        data->snowSurfaceHeight = height;
    }

    bool screenFilled = true;
    for (int column = 0; column < columnCount; ++column)
    {
        const int bottomDepth = (column < static_cast<int>(data->snowBottomDepth.size()))
            ? data->snowBottomDepth[static_cast<size_t>(column)]
            : 0;
        int textDepth = 0;
        for (size_t layer = 0; layer < data->snowTextLayerDepth.size(); ++layer)
        {
            if (column < static_cast<int>(data->snowTextLayerDepth[layer].size()))
            {
                textDepth += data->snowTextLayerDepth[layer][static_cast<size_t>(column)];
            }
        }
        if (bottomDepth + textDepth < height)
        {
            screenFilled = false;
            break;
        }
    }

    const double spawnRatePerSecond = std::clamp(
        static_cast<double>(width) * kSnowPhysics.spawnRatePerPixel,
        kSnowPhysics.spawnRateMin,
        kSnowPhysics.spawnRateMax);
    if (screenFilled)
    {
        data->snowSpawnAccumulator = 0.0;
    }
    else
    {
        data->snowSpawnAccumulator += spawnRatePerSecond * deltaSeconds;
    }
    const double maxPendingSpawns = 4096.0;
    data->snowSpawnAccumulator = std::min(data->snowSpawnAccumulator, maxPendingSpawns);
    int spawnCount = static_cast<int>(data->snowSpawnAccumulator);
    data->snowSpawnAccumulator -= spawnCount;
    for (auto& layerCooldown : data->snowTextLayerReleaseCooldown)
    {
        for (auto& cooldown : layerCooldown)
        {
            if (cooldown > 0)
            {
                --cooldown;
            }
        }
    }
    for (auto& layerInstability : data->snowTextLayerInstability)
    {
        for (auto& instability : layerInstability)
        {
            instability = std::max(0.0f, instability - static_cast<float>(kSnowPhysics.textInstabilityDecay * deltaSeconds));
        }
    }
    for (auto& loosenessLayer : data->snowTextLayerLooseness)
    {
        for (auto& looseness : loosenessLayer)
        {
            looseness = std::max(0.0f, looseness - static_cast<float>(kSnowPhysics.textLoosenessDecay * deltaSeconds));
        }
    }
    for (auto& fractureLayer : data->snowTextLayerFracture)
    {
        for (auto& fracture : fractureLayer)
        {
            fracture = std::max(0.0f, fracture - static_cast<float>(kSnowPhysics.textFractureDecay * deltaSeconds));
        }
    }
    const size_t maxActiveSnowflakes = kSnowPhysics.maxActiveSnowflakes;
    while (!screenFilled && spawnCount > 0 && data->snowflakes.size() < maxActiveSnowflakes)
    {
        OverlayWindowData::Snowflake flake{};
        const float spawnMargin = std::min(14.0f, std::max(4.0f, static_cast<float>(width) * 0.015f));
        const float usableWidth = std::max(1.0f, static_cast<float>(width - 1) - spawnMargin * 2.0f);
        flake.x = spawnMargin + NextSnowRandom(data) * usableWidth;
        flake.y = -20.0f - NextSnowRandom(data) * 80.0f;
        flake.speed = kSnowPhysics.snowflakeMinSpeed + NextSnowRandom(data) * kSnowPhysics.snowflakeSpeedRange;
        flake.accelerationY = 0.0f;
        flake.drift = kSnowPhysics.snowflakeDriftMin +
            NextSnowRandom(data) * (kSnowPhysics.snowflakeDriftMax - kSnowPhysics.snowflakeDriftMin);
        flake.radius = kSnowPhysics.snowflakeMinRadius +
            static_cast<int>(NextSnowRandom(data) * static_cast<float>(kSnowPhysics.snowflakeRadiusRange));
        flake.weight = std::max(1, flake.radius - 1);
        flake.alpha = 0.70f + NextSnowRandom(data) * 0.25f;
        flake.state = OverlayWindowData::SnowflakeState::Falling;
        flake.source = OverlayWindowData::SnowflakeSource::Sky;
        data->snowflakes.push_back(flake);
        --spawnCount;
    }

    for (auto it = data->snowflakes.begin(); it != data->snowflakes.end();)
    {
        auto& flake = *it;
        if (flake.textIgnoreFrames > 0)
        {
            --flake.textIgnoreFrames;
            if (flake.textIgnoreFrames == 0)
            {
                flake.ignoreTextSurface = false;
            }
        }
        if (flake.ignoreTextSurface && flake.textIgnoreUntilY >= 0.0f && flake.y >= flake.textIgnoreUntilY)
        {
            flake.ignoreTextSurface = false;
            flake.textIgnoreUntilY = -1.0f;
        }

        if (flake.source == OverlayWindowData::SnowflakeSource::TextSlide)
        {
            flake.speed += flake.accelerationY * static_cast<float>(deltaSeconds);
            flake.speed = std::min(flake.speed, kSnowPhysics.chunkMaxSpeed);
            flake.drift *= kSnowPhysics.chunkDriftDamping;
            flake.rotation += flake.angularVelocity * static_cast<float>(deltaSeconds);
        }

        const float sideMargin = std::min(14.0f, std::max(4.0f, static_cast<float>(width) * 0.015f));
        const float targetX = std::clamp(
            flake.x + static_cast<float>(flake.drift * deltaSeconds),
            sideMargin,
            static_cast<float>(width - 1) - sideMargin);
        const float targetY = flake.y + static_cast<float>(flake.speed * deltaSeconds);
        const float moveDx = targetX - flake.x;
        const float moveDy = targetY - flake.y;
        const int subSteps = std::max(1, static_cast<int>(std::ceil(std::max(std::fabs(moveDx), std::fabs(moveDy)) / std::max(1.0f, static_cast<float>(flake.radius)))));
        bool settledThisFrame = false;

        for (int step = 0; step < subSteps; ++step)
        {
            flake.x += moveDx / static_cast<float>(subSteps);
            flake.y += moveDy / static_cast<float>(subSteps);

            const int column = std::clamp(static_cast<int>(flake.x) / data->snowColumnWidth, 0, columnCount - 1);
            const int bottomSurfaceY = height - data->snowBottomDepth[static_cast<size_t>(column)] - flake.radius;
            int targetLayer = -1;
            int textSurfaceY = bottomSurfaceY;
            if (!flake.ignoreTextSurface)
            {
                for (size_t layer = 0; layer < data->snowTextLayerTop.size(); ++layer)
                {
                    if (column >= static_cast<int>(data->snowTextLayerTop[layer].size()))
                    {
                        continue;
                    }
                    const int textTop = data->snowTextLayerTop[layer][static_cast<size_t>(column)];
                    const int textBottom = data->snowTextLayerBottom[layer][static_cast<size_t>(column)];
                    const int textCapacity = data->snowTextLayerCapacity[layer][static_cast<size_t>(column)];
                    const int textDepth = data->snowTextLayerDepth[layer][static_cast<size_t>(column)];
                    if (textTop < 0 || textBottom < 0 || textCapacity <= 0)
                    {
                        continue;
                    }
                    if (flake.y > static_cast<float>(textBottom + flake.radius))
                    {
                        continue;
                    }
                    const int candidateSurfaceY = textTop - textDepth - flake.radius;
                    if (candidateSurfaceY <= bottomSurfaceY)
                    {
                        textSurfaceY = candidateSurfaceY;
                        targetLayer = static_cast<int>(layer);
                        break;
                    }
                }
            }

            const int landingY = (targetLayer >= 0) ? std::min(bottomSurfaceY, textSurfaceY) : bottomSurfaceY;
            if (flake.y >= static_cast<float>(landingY))
            {
                const bool settledOnText = targetLayer >= 0 && (textSurfaceY <= bottomSurfaceY);
                if (settledOnText)
                {
                    if (flake.source == OverlayWindowData::SnowflakeSource::TextSlide && !flake.profile.empty())
                    {
                        auto& targetDepth = data->snowTextLayerDepth[static_cast<size_t>(targetLayer)];
                        auto& targetTop = data->snowTextLayerTop[static_cast<size_t>(targetLayer)];
                        auto& targetInstability = data->snowTextLayerInstability[static_cast<size_t>(targetLayer)];
                        const int center = static_cast<int>(flake.profile.size() / 2);
                        for (size_t profileIndex = 0; profileIndex < flake.profile.size(); ++profileIndex)
                        {
                            const int targetColumnIndex = column + static_cast<int>(profileIndex) - center;
                            if (targetColumnIndex < 0 || targetColumnIndex >= columnCount)
                            {
                                continue;
                            }
                            if (targetColumnIndex >= static_cast<int>(targetTop.size()) ||
                                targetTop[static_cast<size_t>(targetColumnIndex)] < 0)
                            {
                                continue;
                            }
                            targetDepth[static_cast<size_t>(targetColumnIndex)] += flake.profile[profileIndex];
                            targetInstability[static_cast<size_t>(targetColumnIndex)] +=
                                static_cast<float>(flake.profile[profileIndex]) * kSnowPhysics.textInstabilityChunkGain;
                        }

                        if (targetLayer < static_cast<int>(data->snowTextLayerReleaseCooldown.size()))
                        {
                            auto& layerCooldown = data->snowTextLayerReleaseCooldown[static_cast<size_t>(targetLayer)];
                            const int leftColumn = std::max(0, column - center - 1);
                            const int rightColumn = std::min(columnCount - 1, column + center + 1);
                            for (int cooldownColumn = leftColumn; cooldownColumn <= rightColumn; ++cooldownColumn)
                            {
                                if (cooldownColumn < static_cast<int>(layerCooldown.size()))
                                {
                                    layerCooldown[static_cast<size_t>(cooldownColumn)] =
                                        std::max(layerCooldown[static_cast<size_t>(cooldownColumn)], 24);
                                }
                            }
                        }
                    }
                    else
                    {
                        const int snowStep = std::max(1, flake.weight);
                        auto& targetDepth = data->snowTextLayerDepth[static_cast<size_t>(targetLayer)];
                        auto& targetTop = data->snowTextLayerTop[static_cast<size_t>(targetLayer)];
                        auto& targetInstability = data->snowTextLayerInstability[static_cast<size_t>(targetLayer)];
                        AddSoftSnowToTextLayer(targetDepth, targetTop, column, snowStep);
                        const int left = std::max(0, column - 2);
                        const int right = std::min(columnCount - 1, column + 2);
                        for (int affected = left; affected <= right; ++affected)
                        {
                            if (targetTop[static_cast<size_t>(affected)] >= 0)
                            {
                                targetInstability[static_cast<size_t>(affected)] +=
                                    (affected == column) ? kSnowPhysics.textInstabilityCenterGain : kSnowPhysics.textInstabilitySideGain;
                            }
                        }
                    }
                    if (flake.source == OverlayWindowData::SnowflakeSource::TextSlide &&
                        targetLayer < static_cast<int>(data->snowTextLayerReleaseCooldown.size()))
                    {
                        auto& layerCooldown = data->snowTextLayerReleaseCooldown[static_cast<size_t>(targetLayer)];
                        const int leftColumn = std::max(0, column - 2);
                        const int rightColumn = std::min(columnCount - 1, column + 2);
                        for (int cooldownColumn = leftColumn; cooldownColumn <= rightColumn; ++cooldownColumn)
                        {
                            if (cooldownColumn < static_cast<int>(layerCooldown.size()))
                            {
                                layerCooldown[static_cast<size_t>(cooldownColumn)] =
                                    std::max(layerCooldown[static_cast<size_t>(cooldownColumn)], 18);
                            }
                        }
                    }
                }
                else
                {
                    const int snowStep = std::max(1, flake.weight);
                    AddSnowDepthSpread(data->snowBottomDepth, nullptr, column, snowStep, true);
                }
                settledThisFrame = true;
                break;
            }
        }

        if (settledThisFrame)
        {
            it = data->snowflakes.erase(it);
            continue;
        }

        ++it;
    }

    RelaxSnowDepths(data->snowBottomDepth, kSnowPhysics.bottomRelaxSlope, true);
    for (size_t layer = 0; layer < data->snowTextLayerDepth.size(); ++layer)
    {
        RelaxTextSnowDepths(
            data->snowTextLayerDepth[layer],
            data->snowTextLayerTop[layer],
            (layer < data->snowTextLayerInstability.size()) ? &data->snowTextLayerInstability[layer] : nullptr);
    }
    ReleaseTextSnowAvalanches(data);
    for (size_t layer = 0; layer < data->snowTextLayerDepth.size(); ++layer)
    {
        RelaxTextSnowDepths(
            data->snowTextLayerDepth[layer],
            data->snowTextLayerTop[layer],
            (layer < data->snowTextLayerInstability.size()) ? &data->snowTextLayerInstability[layer] : nullptr);
    }
    RelaxSnowDepths(data->snowBottomDepth, kSnowPhysics.bottomRelaxSlope, true);

    InvalidateRect(overlay, nullptr, FALSE);
}

void UpdateSnowForCurrentOverlays()
{
    for (HWND overlay : g_app.overlays)
    {
        UpdateSnowForOverlay(overlay);
    }
}

void AddRainDepthSpread(std::vector<int>& depths, const std::vector<int>* mask, int centerColumn, int amount)
{
    if (depths.empty() || amount <= 0)
    {
        return;
    }

    for (int remaining = amount; remaining > 0; --remaining)
    {
        for (int offset : { 0, -1, 1, -2, 2 })
        {
            const int column = centerColumn + offset;
            if (column < 0 || column >= static_cast<int>(depths.size()))
            {
                continue;
            }
            if (mask && (*mask)[static_cast<size_t>(column)] < 0)
            {
                continue;
            }
            ++depths[static_cast<size_t>(column)];
            break;
        }
    }
}

void SpawnRainFlowDrop(OverlayWindowData* data, size_t layer, int releaseColumn, int weight, bool fromLeft)
{
    if (!data || layer >= data->snowTextLayerBottom.size() || releaseColumn < 0 ||
        releaseColumn >= static_cast<int>(data->snowTextLayerBottom[layer].size()) || weight <= 0)
    {
        return;
    }

    const auto& layerBottom = data->snowTextLayerBottom[layer];
    const auto& layerTop = data->snowTextLayerTop[layer];
    if (layerBottom[static_cast<size_t>(releaseColumn)] < 0 || layerTop[static_cast<size_t>(releaseColumn)] < 0)
    {
        return;
    }

    OverlayWindowData::RainDrop drop{};
    drop.x = static_cast<float>(releaseColumn * data->snowColumnWidth + (data->snowColumnWidth / 2));
    drop.y = static_cast<float>(layerBottom[static_cast<size_t>(releaseColumn)] - 1);
    drop.vx = fromLeft ? -10.0f : 10.0f;
    drop.vy = 180.0f + static_cast<float>(weight) * 12.0f;
    drop.length = 10.0f + static_cast<float>(weight) * 1.5f;
    drop.weight = weight;
    drop.alpha = 0.82f;
    drop.ignoreTextSurface = true;
    drop.textIgnoreUntilY = static_cast<float>(layerBottom[static_cast<size_t>(releaseColumn)] + 2);
    drop.fromFlow = true;
    drop.profile.assign(3, std::max(1, weight / 3));
    data->rainDrops.push_back(std::move(drop));
}

void FlowRainDepths(std::vector<int>& depths, const std::vector<int>* mask, bool flatten)
{
    if (depths.size() < 2)
    {
        return;
    }

    for (int pass = 0; pass < 2; ++pass)
    {
        for (size_t i = 1; i < depths.size(); ++i)
        {
            const bool validLeft = !mask || (*mask)[i - 1] >= 0;
            const bool validRight = !mask || (*mask)[i] >= 0;
            if (!validLeft || !validRight)
            {
                continue;
            }
            while (depths[i] > depths[i - 1] + 1)
            {
                --depths[i];
                ++depths[i - 1];
            }
            while (depths[i - 1] > depths[i] + 1)
            {
                --depths[i - 1];
                ++depths[i];
            }
        }
    }

    if (flatten && depths.size() >= 3)
    {
        for (size_t i = 1; i + 1 < depths.size(); ++i)
        {
            const int average = (depths[i - 1] + depths[i] * 2 + depths[i + 1]) / 4;
            depths[i] = average;
        }
    }
}

void ReleaseRainFromTextLayers(OverlayWindowData* data)
{
    if (!data)
    {
        return;
    }

    for (size_t layer = 0; layer < data->rainTextLayerDepth.size(); ++layer)
    {
        auto& layerDepth = data->rainTextLayerDepth[layer];
        auto& layerTop = data->snowTextLayerTop[layer];
        auto& layerBottom = data->snowTextLayerBottom[layer];
        auto& cooldown = data->rainTextLayerFlowCooldown[layer];

        for (size_t start = 0; start < layerDepth.size();)
        {
            if (layerTop[start] < 0)
            {
                ++start;
                continue;
            }

            size_t end = start;
            while (end + 1 < layerDepth.size() && layerTop[end + 1] >= 0)
            {
                ++end;
            }

            const int edgeSpan = std::min(3, static_cast<int>(end - start + 1));
            auto releaseEdge = [&](bool left)
            {
                int edgeWater = 0;
                for (int i = 0; i < edgeSpan; ++i)
                {
                    const size_t index = left ? (start + i) : (end - i);
                    if (cooldown[index] > 0)
                    {
                        continue;
                    }
                    edgeWater += layerDepth[index];
                }
                if (edgeWater < 7)
                {
                    return;
                }

                int weight = std::min(3, edgeWater / 4);
                int removed = 0;
                for (int i = 0; i < edgeSpan && removed < weight; ++i)
                {
                    const size_t index = left ? (start + i) : (end - i);
                    while (layerDepth[index] > 0 && removed < weight)
                    {
                        --layerDepth[index];
                        ++removed;
                    }
                    cooldown[index] = std::max(cooldown[index], 8);
                }
                if (removed > 0)
                {
                    SpawnRainFlowDrop(data, layer, static_cast<int>(left ? start : end), removed, left);
                }
            };

            releaseEdge(true);
            releaseEdge(false);
            start = end + 1;
        }
    }
}

void UpdateRainForOverlay(HWND overlay)
{
    auto* data = reinterpret_cast<OverlayWindowData*>(GetWindowLongPtrW(overlay, GWLP_USERDATA));
    if (!data || !data->rainEnabled)
    {
        return;
    }

    RECT rect{};
    GetClientRect(overlay, &rect);
    const int width = std::max(1, static_cast<int>(rect.right - rect.left));
    const int height = std::max(1, static_cast<int>(rect.bottom - rect.top));
    const int columnCount = std::max(1, (width + data->snowColumnWidth - 1) / data->snowColumnWidth);
    const ULONGLONG nowTick = GetTickCount64();
    double deltaSeconds = 1.0 / 60.0;
    if (data->lastSnowUpdateTick != 0 && nowTick > data->lastSnowUpdateTick)
    {
        deltaSeconds = static_cast<double>(nowTick - data->lastSnowUpdateTick) / 1000.0;
    }
    data->lastSnowUpdateTick = nowTick;
    deltaSeconds = std::clamp(deltaSeconds, 1.0 / 240.0, 0.05);

    if (static_cast<int>(data->rainBottomDepth.size()) != columnCount)
    {
        data->rainBottomDepth.assign(static_cast<size_t>(columnCount), 0);
        data->rainTextLayerDepth.clear();
        data->rainTextLayerFlowCooldown.clear();
        data->rainDrops.clear();
        data->snowTextSurfaceReady = false;
        data->snowSurfaceWidth = width;
        data->snowSurfaceHeight = height;
    }

    while (data->rainTextLayerDepth.size() < data->snowTextLayerTop.size())
    {
        data->rainTextLayerDepth.push_back(std::vector<int>(static_cast<size_t>(columnCount), 0));
        data->rainTextLayerFlowCooldown.push_back(std::vector<int>(static_cast<size_t>(columnCount), 0));
    }

    data->snowSpawnAccumulator += std::clamp(static_cast<double>(width) * 0.20, 36.0, 220.0) * deltaSeconds;
    const size_t maxActiveDrops = 1200;
    while (data->snowSpawnAccumulator >= 1.0 && data->rainDrops.size() < maxActiveDrops)
    {
        OverlayWindowData::RainDrop drop{};
        drop.x = NextSnowRandom(data) * static_cast<float>(width - 1);
        drop.y = -20.0f - NextSnowRandom(data) * 60.0f;
        drop.vx = -12.0f + NextSnowRandom(data) * 8.0f;
        drop.vy = 210.0f + NextSnowRandom(data) * 90.0f;
        drop.length = 10.0f + NextSnowRandom(data) * 10.0f;
        drop.weight = 1 + static_cast<int>(NextSnowRandom(data) * 2.0f);
        drop.alpha = 0.55f + NextSnowRandom(data) * 0.25f;
        data->rainDrops.push_back(std::move(drop));
        data->snowSpawnAccumulator -= 1.0;
    }

    for (auto& layerCooldown : data->rainTextLayerFlowCooldown)
    {
        for (auto& cooldown : layerCooldown)
        {
            if (cooldown > 0)
            {
                --cooldown;
            }
        }
    }

    for (auto it = data->rainDrops.begin(); it != data->rainDrops.end();)
    {
        auto& drop = *it;
        if (drop.ignoreTextSurface && drop.textIgnoreUntilY >= 0.0f && drop.y >= drop.textIgnoreUntilY)
        {
            drop.ignoreTextSurface = false;
            drop.textIgnoreUntilY = -1.0f;
        }

        drop.vy += static_cast<float>(180.0 * deltaSeconds);
        drop.x += drop.vx * static_cast<float>(deltaSeconds);
        drop.y += drop.vy * static_cast<float>(deltaSeconds);

        const int column = std::clamp(static_cast<int>(drop.x) / data->snowColumnWidth, 0, columnCount - 1);
        const int bottomSurfaceY = height - data->rainBottomDepth[static_cast<size_t>(column)] - 1;
        int targetLayer = -1;
        int textSurfaceY = bottomSurfaceY;
        if (!drop.ignoreTextSurface)
        {
            for (size_t layer = 0; layer < data->snowTextLayerTop.size(); ++layer)
            {
                if (column >= static_cast<int>(data->snowTextLayerTop[layer].size()) ||
                    column >= static_cast<int>(data->rainTextLayerDepth[layer].size()))
                {
                    continue;
                }
                const int textTop = data->snowTextLayerTop[layer][static_cast<size_t>(column)];
                const int textBottom = data->snowTextLayerBottom[layer][static_cast<size_t>(column)];
                if (textTop < 0 || textBottom < 0)
                {
                    continue;
                }
                if (drop.y > static_cast<float>(textBottom + 2))
                {
                    continue;
                }
                const int candidateSurfaceY = textTop - data->rainTextLayerDepth[layer][static_cast<size_t>(column)] - 1;
                if (candidateSurfaceY <= bottomSurfaceY)
                {
                    targetLayer = static_cast<int>(layer);
                    textSurfaceY = candidateSurfaceY;
                    break;
                }
            }
        }

        const int landingY = (targetLayer >= 0) ? std::min(bottomSurfaceY, textSurfaceY) : bottomSurfaceY;
        if (drop.y >= static_cast<float>(landingY))
        {
            if (targetLayer >= 0 && textSurfaceY <= bottomSurfaceY)
            {
                if (drop.fromFlow && !drop.profile.empty())
                {
                    auto& targetDepth = data->rainTextLayerDepth[static_cast<size_t>(targetLayer)];
                    const int center = static_cast<int>(drop.profile.size() / 2);
                    for (size_t i = 0; i < drop.profile.size(); ++i)
                    {
                        const int targetColumnIndex = column + static_cast<int>(i) - center;
                        if (targetColumnIndex < 0 || targetColumnIndex >= columnCount)
                        {
                            continue;
                        }
                        if (data->snowTextLayerTop[static_cast<size_t>(targetLayer)][static_cast<size_t>(targetColumnIndex)] < 0)
                        {
                            continue;
                        }
                        targetDepth[static_cast<size_t>(targetColumnIndex)] += drop.profile[i];
                    }
                    auto& cooldown = data->rainTextLayerFlowCooldown[static_cast<size_t>(targetLayer)];
                    const int leftColumn = std::max(0, column - center - 1);
                    const int rightColumn = std::min(columnCount - 1, column + center + 1);
                    for (int i = leftColumn; i <= rightColumn; ++i)
                    {
                        cooldown[static_cast<size_t>(i)] = std::max(cooldown[static_cast<size_t>(i)], 18);
                    }
                }
                else
                {
                    AddRainDepthSpread(
                        data->rainTextLayerDepth[static_cast<size_t>(targetLayer)],
                        &data->snowTextLayerTop[static_cast<size_t>(targetLayer)],
                        column,
                        drop.weight);
                }
            }
            else
            {
                AddRainDepthSpread(data->rainBottomDepth, nullptr, column, drop.weight);
            }
            it = data->rainDrops.erase(it);
            continue;
        }

        if (drop.y > static_cast<float>(height + 40))
        {
            AddRainDepthSpread(data->rainBottomDepth, nullptr, column, drop.weight);
            it = data->rainDrops.erase(it);
            continue;
        }

        ++it;
    }

    for (size_t layer = 0; layer < data->rainTextLayerDepth.size(); ++layer)
    {
        FlowRainDepths(data->rainTextLayerDepth[layer], &data->snowTextLayerTop[layer], false);
    }
    ReleaseRainFromTextLayers(data);
    FlowRainDepths(data->rainBottomDepth, nullptr, true);
    InvalidateRect(overlay, nullptr, FALSE);
}

void UpdateRainForCurrentOverlays()
{
    for (HWND overlay : g_app.overlays)
    {
        UpdateRainForOverlay(overlay);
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
    if (!g_app.activeCodeRed)
    {
        if (g_app.config.weatherEffect == WeatherEffect::Snow)
        {
            EnableSnowEffectForCurrentOverlays();
        }
        else if (g_app.config.weatherEffect == WeatherEffect::Rain)
        {
            EnableRainEffectForCurrentOverlays();
        }
    }
    PauseWorkTimeTracking();
    CaptureDismissInputBaseline();
    SetTimer(g_app.mainWindow, kDismissWaitTimerId, 10, nullptr);
}

void CheckDismissInput()
{
    if (!g_app.waitingDismissInput)
    {
        return;
    }

    if (!g_app.activeCodeRed)
    {
        if (g_app.config.weatherEffect == WeatherEffect::Snow)
        {
            UpdateSnowForCurrentOverlays();
        }
        else if (g_app.config.weatherEffect == WeatherEffect::Rain)
        {
            UpdateRainForCurrentOverlays();
        }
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

bool ShouldDismissCurrentReminderByEscape()
{
    const bool escapeDown = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
    return escapeDown && !g_app.overlayStartEscapeDown;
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
    g_app.overlayStartEscapeDown = false;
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
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT:
    {
        PAINTSTRUCT ps{};
        HDC hdc = BeginPaint(hwnd, &ps);

        RECT rect{};
        GetClientRect(hwnd, &rect);

        HDC bufferDc = CreateCompatibleDC(hdc);
        const int bufferWidth = std::max(1, static_cast<int>(rect.right - rect.left));
        const int bufferHeight = std::max(1, static_cast<int>(rect.bottom - rect.top));
        HBITMAP bufferBitmap = CreateCompatibleBitmap(hdc, bufferWidth, bufferHeight);
        HBITMAP oldBitmap = static_cast<HBITMAP>(SelectObject(bufferDc, bufferBitmap));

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
        GradientFill(bufferDc, vertices, 2, &gradientRect, 1, GRADIENT_FILL_RECT_V);

        SetBkMode(bufferDc, TRANSPARENT);
        const COLORREF textColor = data ? data->textColor : g_app.config.textColor;
        SetTextColor(bufferDc, textColor);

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

        RECT textRect = GetOverlayTextRect(rect);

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
            HFONT old = static_cast<HFONT>(SelectObject(bufferDc, targetFont));
            SIZE size{};
            GetTextExtentPoint32W(bufferDc, &ch, 1, &size);
            SelectObject(bufferDc, old);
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
        const int overlayWidth = static_cast<int>(rect.right - rect.left);
        const int overlayHeight = static_cast<int>(rect.bottom - rect.top);
        const int snowColumnWidth = data ? data->snowColumnWidth : 4;
        const int snowColumnCount = std::max(1, (overlayWidth + snowColumnWidth - 1) / snowColumnWidth);
        if (data)
        {
            if (static_cast<int>(data->snowTextTop.size()) != snowColumnCount)
            {
                data->snowTextTop.assign(static_cast<size_t>(snowColumnCount), -1);
                data->snowTextSurfaceReady = false;
            }
            if (data->snowSurfaceWidth != overlayWidth || data->snowSurfaceHeight != overlayHeight)
            {
                data->snowSurfaceWidth = overlayWidth;
                data->snowSurfaceHeight = overlayHeight;
                data->snowTextSurfaceReady = false;
            }
        }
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
        HFONT old = static_cast<HFONT>(SelectObject(bufferDc, chineseFont));
        GetTextMetricsW(bufferDc, &tmZh);
        SelectObject(bufferDc, englishFont);
        GetTextMetricsW(bufferDc, &tmEn);
        SelectObject(bufferDc, old);

        const int lineHeight = std::max(static_cast<int>(tmZh.tmHeight), static_cast<int>(tmEn.tmHeight)) + 4;
        const int textHeight = static_cast<int>(lines.size()) * lineHeight;
        int y = static_cast<int>(textRect.top) + std::max(0, (textAreaHeight - textHeight) / 2);

        std::vector<POINT> lineOrigins;
        lineOrigins.reserve(lines.size());
        for (const auto& line : lines)
        {
            int x = textRect.left + std::max(0, (maxWidth - line.width) / 2);
            lineOrigins.push_back(POINT{ x, y });
            for (const auto& run : line.runs)
            {
                HFONT targetFont = run.useChineseFont ? chineseFont : englishFont;
                HFONT oldRun = static_cast<HFONT>(SelectObject(bufferDc, targetFont));
                TextOutW(bufferDc, x, y, run.text.c_str(), static_cast<int>(run.text.size()));
                SelectObject(bufferDc, oldRun);
                x += run.width;
            }
            y += lineHeight;
            if (y > textRect.bottom)
            {
                break;
            }
        }

        if (data && (data->snowEnabled || data->rainEnabled) && !data->snowTextSurfaceReady)
        {
            data->snowTextTop.assign(static_cast<size_t>(snowColumnCount), -1);
            data->snowTextBottom.assign(static_cast<size_t>(snowColumnCount), -1);
            data->snowTextCapacity.assign(static_cast<size_t>(snowColumnCount), 0);
            data->snowTextSegment.assign(static_cast<size_t>(snowColumnCount), -1);
            data->snowTextAvalancheCooldown.assign(static_cast<size_t>(snowColumnCount), 0);
            data->snowTextLayerTop.clear();
            data->snowTextLayerBottom.clear();
            data->snowTextLayerDepth.clear();
            data->snowTextLayerCapacity.clear();
            data->snowTextLayerReleaseCooldown.clear();
            data->snowTextLayerInstability.clear();
            data->snowTextLayerLooseness.clear();
            data->snowTextLayerFracture.clear();
            data->rainTextLayerDepth.clear();
            data->rainTextLayerFlowCooldown.clear();

            auto buildTextPath = [&]()
            {
                BeginPath(bufferDc);
                for (size_t lineIndex = 0; lineIndex < lineOrigins.size() && lineIndex < lines.size(); ++lineIndex)
                {
                    int x = lineOrigins[lineIndex].x;
                    const int pathY = lineOrigins[lineIndex].y;
                    for (const auto& run : lines[lineIndex].runs)
                    {
                        HFONT targetFont = run.useChineseFont ? chineseFont : englishFont;
                        HFONT oldRun = static_cast<HFONT>(SelectObject(bufferDc, targetFont));
                        TextOutW(bufferDc, x, pathY, run.text.c_str(), static_cast<int>(run.text.size()));
                        SelectObject(bufferDc, oldRun);
                        x += run.width;
                    }
                }
                EndPath(bufferDc);
            };

            HPEN outlinePen = CreatePen(PS_SOLID, 1, textColor);
            HGDIOBJ oldOutlinePen = SelectObject(bufferDc, outlinePen);
            HGDIOBJ oldOutlineBrush = SelectObject(bufferDc, GetStockObject(NULL_BRUSH));
            buildTextPath();
            StrokePath(bufferDc);
            SelectObject(bufferDc, oldOutlineBrush);
            SelectObject(bufferDc, oldOutlinePen);
            DeleteObject(outlinePen);

            buildTextPath();
            HRGN glyphFillRegion = PathToRegion(bufferDc);

            buildTextPath();
            HPEN supportPen = CreatePen(PS_SOLID, 3, textColor);
            HGDIOBJ oldSupportPen = SelectObject(bufferDc, supportPen);
            WidenPath(bufferDc);
            SelectObject(bufferDc, oldSupportPen);
            DeleteObject(supportPen);
            HRGN glyphSupportRegion = PathToRegion(bufferDc);
            if (glyphSupportRegion)
            {
                for (size_t lineIndex = 0; lineIndex < lineOrigins.size() && lineIndex < lines.size(); ++lineIndex)
                {
                    std::vector<int> layerTop(static_cast<size_t>(snowColumnCount), -1);
                    std::vector<int> layerBottom(static_cast<size_t>(snowColumnCount), -1);
                    std::vector<int> layerDepth(static_cast<size_t>(snowColumnCount), 0);
                    std::vector<int> layerCapacity(static_cast<size_t>(snowColumnCount), 0);
                    std::vector<int> layerCooldown(static_cast<size_t>(snowColumnCount), 0);
                    const int lineY = static_cast<int>(lineOrigins[lineIndex].y);
                    const int bandTop = std::max(0, lineY - 4);
                    const int bandBottom = std::min(overlayHeight - 1, lineY + lineHeight + 4);

                    for (int column = 0; column < snowColumnCount; ++column)
                    {
                        const int xProbe = std::clamp(column * snowColumnWidth + (snowColumnWidth / 2), 0, std::max(0, overlayWidth - 1));
                        bool inside = false;
                        for (int probeY = bandTop; probeY <= bandBottom; ++probeY)
                        {
                            if (PtInRegion(glyphSupportRegion, xProbe, probeY))
                            {
                                layerTop[static_cast<size_t>(column)] = probeY;
                                inside = true;
                                layerBottom[static_cast<size_t>(column)] = probeY;
                                break;
                            }
                        }
                        if (inside)
                        {
                            for (int probeY = layerTop[static_cast<size_t>(column)] + 1; probeY <= bandBottom; ++probeY)
                            {
                                if (PtInRegion(glyphSupportRegion, xProbe, probeY))
                                {
                                    layerBottom[static_cast<size_t>(column)] = probeY;
                                }
                                else
                                {
                                    break;
                                }
                            }
                        }
                    }

                    bool hasLayer = false;
                    for (int start = 0; start < snowColumnCount;)
                    {
                        if (layerTop[static_cast<size_t>(start)] < 0)
                        {
                            ++start;
                            continue;
                        }

                        int end = start;
                        while (end + 1 < snowColumnCount &&
                            layerTop[static_cast<size_t>(end + 1)] >= 0 &&
                            std::abs(layerTop[static_cast<size_t>(end + 1)] - layerTop[static_cast<size_t>(end)]) <= 5)
                        {
                            ++end;
                        }

                        const int runLength = end - start + 1;
                        for (int column = start; column <= end; ++column)
                        {
                            const int distanceToEdge = std::min(column - start, end - column);
                            layerCapacity[static_cast<size_t>(column)] = std::clamp(2 + distanceToEdge / 2, 2, 6);
                            hasLayer = true;
                        }

                        start = end + 1;
                    }

                    if (hasLayer)
                    {
                        data->snowTextLayerTop.push_back(std::move(layerTop));
                        data->snowTextLayerBottom.push_back(std::move(layerBottom));
                        data->snowTextLayerDepth.push_back(std::move(layerDepth));
                        data->snowTextLayerCapacity.push_back(std::move(layerCapacity));
                        data->snowTextLayerReleaseCooldown.push_back(std::move(layerCooldown));
                        data->snowTextLayerInstability.push_back(std::vector<float>(static_cast<size_t>(snowColumnCount), 0.0f));
                        data->snowTextLayerLooseness.push_back(std::vector<float>(static_cast<size_t>(snowColumnCount), 0.0f));
                        data->snowTextLayerFracture.push_back(std::vector<float>(static_cast<size_t>(snowColumnCount), 0.0f));
                        data->rainTextLayerDepth.push_back(std::vector<int>(static_cast<size_t>(snowColumnCount), 0));
                        data->rainTextLayerFlowCooldown.push_back(std::vector<int>(static_cast<size_t>(snowColumnCount), 0));
                    }
                }
            }
            if (glyphFillRegion)
            {
                DeleteObject(glyphFillRegion);
            }
            if (glyphSupportRegion)
            {
                DeleteObject(glyphSupportRegion);
            }
            data->snowTextSurfaceReady = true;
        }

        if (data && data->snowEnabled)
        {
            if (!g_app.snowRenderTarget && g_app.d2dFactory)
            {
                const D2D1_RENDER_TARGET_PROPERTIES properties = D2D1::RenderTargetProperties(
                    D2D1_RENDER_TARGET_TYPE_HARDWARE,
                    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
                    0.0f,
                    0.0f,
                    D2D1_RENDER_TARGET_USAGE_NONE,
                    D2D1_FEATURE_LEVEL_DEFAULT);
                g_app.d2dFactory->CreateDCRenderTarget(&properties, &g_app.snowRenderTarget);
            }

            if (g_app.snowRenderTarget)
            {
                const HRESULT bindHr = g_app.snowRenderTarget->BindDC(bufferDc, &rect);
                if (SUCCEEDED(bindHr))
                {
                    if (!g_app.snowBrush)
                    {
                        g_app.snowRenderTarget->CreateSolidColorBrush(
                            D2D1::ColorF(245.0f / 255.0f, 248.0f / 255.0f, 252.0f / 255.0f, 1.0f),
                            &g_app.snowBrush);
                    }
                    if (!g_app.flakeBrush)
                    {
                        g_app.snowRenderTarget->CreateSolidColorBrush(
                            D2D1::ColorF(247.0f / 255.0f, 249.0f / 255.0f, 252.0f / 255.0f, 0.93f),
                            &g_app.flakeBrush);
                    }
                    if (!g_app.rainBrush)
                    {
                        g_app.snowRenderTarget->CreateSolidColorBrush(
                            D2D1::ColorF(120.0f / 255.0f, 180.0f / 255.0f, 245.0f / 255.0f, 0.58f),
                            &g_app.rainBrush);
                    }
                    if (!g_app.rainDropBrush)
                    {
                        g_app.snowRenderTarget->CreateSolidColorBrush(
                            D2D1::ColorF(185.0f / 255.0f, 220.0f / 255.0f, 255.0f / 255.0f, 0.72f),
                            &g_app.rainDropBrush);
                    }
                }
            }

            auto shapeDepthAt = [&](const std::vector<int>& values, int index) -> float
            {
                return SmoothedSnowDepth(values, index);
            };

            auto drawBottomSnowPile = [&]()
            {
                if (!g_app.snowRenderTarget || !g_app.snowBrush || !g_app.d2dFactory)
                {
                    return;
                }

                std::vector<D2D1_POINT_2F> points;
                points.reserve(static_cast<size_t>(snowColumnCount * 3) + 4);
                points.push_back(D2D1::Point2F(0.0f, static_cast<float>(overlayHeight)));
                const float firstTop = static_cast<float>(overlayHeight) - shapeDepthAt(data->snowBottomDepth, 0) * 1.15f;
                points.push_back(D2D1::Point2F(0.0f, std::clamp(firstTop, 0.0f, static_cast<float>(overlayHeight))));
                for (int column = 0; column < snowColumnCount; ++column)
                {
                    const float leftDepth = shapeDepthAt(data->snowBottomDepth, column) * 1.15f;
                    const float rightDepth = shapeDepthAt(data->snowBottomDepth, std::min(snowColumnCount - 1, column + 1)) * 1.15f;
                    const float x0 = static_cast<float>(column * snowColumnWidth);
                    const float x1 = static_cast<float>(std::min(overlayWidth, (column + 1) * snowColumnWidth));
                    const float y0 = std::clamp(static_cast<float>(overlayHeight) - leftDepth, 0.0f, static_cast<float>(overlayHeight));
                    const float y1 = std::clamp(static_cast<float>(overlayHeight) - rightDepth, 0.0f, static_cast<float>(overlayHeight));
                    const float xm = (x0 + x1) * 0.5f;
                    const float ym = (y0 + y1) * 0.5f - std::fabs(y1 - y0) * 0.12f;
                    points.push_back(D2D1::Point2F(xm, ym));
                    points.push_back(D2D1::Point2F(x1, y1));
                }
                points.push_back(D2D1::Point2F(static_cast<float>(overlayWidth), static_cast<float>(overlayHeight)));

                ID2D1PathGeometry* geometry = nullptr;
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(g_app.d2dFactory->CreatePathGeometry(&geometry)) && geometry &&
                    SUCCEEDED(geometry->Open(&sink)) && sink)
                {
                    sink->BeginFigure(points.front(), D2D1_FIGURE_BEGIN_FILLED);
                    sink->AddLines(points.data() + 1, static_cast<UINT32>(points.size() - 1));
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    sink->Close();
                    g_app.snowRenderTarget->FillGeometry(geometry, g_app.snowBrush);
                }
                SafeRelease(sink);
                SafeRelease(geometry);
            };

            auto drawTextSnowCaps = [&]()
            {
                if (!g_app.snowRenderTarget || !g_app.snowBrush)
                {
                    return;
                }

                for (size_t layer = 0; layer < data->snowTextLayerTop.size(); ++layer)
                {
                    int start = 0;
                    while (start < snowColumnCount)
                    {
                        if (data->snowTextLayerTop[layer][static_cast<size_t>(start)] < 0)
                        {
                            ++start;
                            continue;
                        }

                        int end = start;
                        while (end + 1 < snowColumnCount &&
                            data->snowTextLayerTop[layer][static_cast<size_t>(end + 1)] >= 0 &&
                            std::abs(
                                data->snowTextLayerTop[layer][static_cast<size_t>(end + 1)] -
                                data->snowTextLayerTop[layer][static_cast<size_t>(end)]) <= 5)
                        {
                            ++end;
                        }

                        std::vector<D2D1_POINT_2F> topPoints;
                        std::vector<D2D1_POINT_2F> basePoints;
                        topPoints.reserve(static_cast<size_t>((end - start + 1) * 2 + 2));
                        basePoints.reserve(static_cast<size_t>(end - start + 2));
                        bool hasSnow = false;
                        topPoints.push_back(D2D1::Point2F(
                            static_cast<float>(start * snowColumnWidth),
                            static_cast<float>(data->snowTextLayerTop[layer][static_cast<size_t>(start)]) + 2.0f));

                        for (int column = start; column <= end; ++column)
                        {
                            const float textTop = static_cast<float>(data->snowTextLayerTop[layer][static_cast<size_t>(column)]);
                            const float rawDepth = SmoothedSnowDepth(data->snowTextLayerDepth[layer], column);
                            const float depth = rawDepth * 0.64f;
                            const float x0 = static_cast<float>(column * snowColumnWidth) - 1.1f;
                            const float x1 = static_cast<float>(std::min(overlayWidth, (column + 1) * snowColumnWidth)) + 1.1f;
                            const float y0 = textTop - depth + 1.75f;
                            const float nextDepth = SmoothedSnowDepth(data->snowTextLayerDepth[layer], std::min(end, column + 1)) * 0.64f;
                            const float nextTop = static_cast<float>(data->snowTextLayerTop[layer][static_cast<size_t>(std::min(end, column + 1))]);
                            const float y1 = nextTop - nextDepth + 1.75f;
                            const float xm = (x0 + x1) * 0.5f;
                            const float crest = std::min(y0, y1) - std::fabs(y1 - y0) * 0.025f - std::min(0.35f, depth * 0.020f);
                            topPoints.push_back(D2D1::Point2F(xm, crest));
                            topPoints.push_back(D2D1::Point2F(x1, y1));
                            hasSnow = hasSnow || rawDepth > 0.2f;
                            basePoints.push_back(D2D1::Point2F(x1, textTop + 2.25f));
                        }

                        basePoints.push_back(D2D1::Point2F(
                            static_cast<float>(start * snowColumnWidth),
                            static_cast<float>(data->snowTextLayerTop[layer][static_cast<size_t>(start)]) + 2.25f));

                        if (hasSnow)
                        {
                            ID2D1PathGeometry* geometry = nullptr;
                            ID2D1GeometrySink* sink = nullptr;
                            if (SUCCEEDED(g_app.d2dFactory->CreatePathGeometry(&geometry)) && geometry &&
                                SUCCEEDED(geometry->Open(&sink)) && sink)
                            {
                                sink->BeginFigure(topPoints.front(), D2D1_FIGURE_BEGIN_FILLED);
                                AddSmoothCurveToSink(sink, topPoints);
                                for (auto it = basePoints.rbegin(); it != basePoints.rend(); ++it)
                                {
                                    sink->AddLine(*it);
                                }
                                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                                sink->Close();
                                g_app.snowRenderTarget->FillGeometry(geometry, g_app.snowBrush);
                            }
                            SafeRelease(sink);
                            SafeRelease(geometry);
                        }

                        start = end + 1;
                    }
                }
            };

            auto drawBottomRainPool = [&]()
            {
                if (!g_app.snowRenderTarget || !g_app.rainBrush || !g_app.d2dFactory || !data->rainEnabled || data->rainBottomDepth.empty())
                {
                    return;
                }

                std::vector<D2D1_POINT_2F> points;
                points.reserve(static_cast<size_t>(snowColumnCount) + 3);
                points.push_back(D2D1::Point2F(0.0f, static_cast<float>(overlayHeight)));
                points.push_back(D2D1::Point2F(0.0f, static_cast<float>(overlayHeight) - shapeDepthAt(data->rainBottomDepth, 0) * 0.65f));
                for (int column = 0; column < snowColumnCount; ++column)
                {
                    const float x = static_cast<float>(std::min(overlayWidth, (column + 1) * snowColumnWidth));
                    const float yTop = static_cast<float>(overlayHeight) - shapeDepthAt(data->rainBottomDepth, column) * 0.65f;
                    points.push_back(D2D1::Point2F(x, yTop));
                }
                points.push_back(D2D1::Point2F(static_cast<float>(overlayWidth), static_cast<float>(overlayHeight)));

                ID2D1PathGeometry* geometry = nullptr;
                ID2D1GeometrySink* sink = nullptr;
                if (SUCCEEDED(g_app.d2dFactory->CreatePathGeometry(&geometry)) && geometry &&
                    SUCCEEDED(geometry->Open(&sink)) && sink)
                {
                    sink->BeginFigure(points.front(), D2D1_FIGURE_BEGIN_FILLED);
                    sink->AddLines(points.data() + 1, static_cast<UINT32>(points.size() - 1));
                    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                    sink->Close();
                    g_app.snowRenderTarget->FillGeometry(geometry, g_app.rainBrush);
                }
                SafeRelease(sink);
                SafeRelease(geometry);
            };

            auto drawTextRainCaps = [&]()
            {
                if (!g_app.snowRenderTarget || !g_app.rainBrush || !data->rainEnabled)
                {
                    return;
                }

                for (size_t layer = 0; layer < data->snowTextLayerTop.size() && layer < data->rainTextLayerDepth.size(); ++layer)
                {
                    int start = 0;
                    while (start < snowColumnCount)
                    {
                        if (data->snowTextLayerTop[layer][static_cast<size_t>(start)] < 0)
                        {
                            ++start;
                            continue;
                        }

                        int end = start;
                        while (end + 1 < snowColumnCount &&
                            data->snowTextLayerTop[layer][static_cast<size_t>(end + 1)] >= 0 &&
                            std::abs(data->snowTextLayerTop[layer][static_cast<size_t>(end + 1)] -
                                data->snowTextLayerTop[layer][static_cast<size_t>(end)]) <= 5)
                        {
                            ++end;
                        }

                        std::vector<D2D1_POINT_2F> points;
                        points.reserve(static_cast<size_t>(end - start + 3));
                        bool hasWater = false;
                        points.push_back(D2D1::Point2F(
                            static_cast<float>(start * snowColumnWidth),
                            static_cast<float>(data->snowTextLayerTop[layer][static_cast<size_t>(start)])));

                        for (int column = start; column <= end; ++column)
                        {
                            const int textTop = data->snowTextLayerTop[layer][static_cast<size_t>(column)];
                            const int rawDepth = data->rainTextLayerDepth[layer][static_cast<size_t>(column)];
                            const float depth = static_cast<float>(rawDepth) * 0.42f;
                            const float x = static_cast<float>(std::min(overlayWidth, (column + 1) * snowColumnWidth));
                            const float yTop = static_cast<float>(textTop) - depth;
                            points.push_back(D2D1::Point2F(x, yTop));
                            hasWater = hasWater || rawDepth > 0;
                        }

                        for (int column = end; column >= start; --column)
                        {
                            const float x = static_cast<float>(column * snowColumnWidth);
                            const float yBase = static_cast<float>(data->snowTextLayerTop[layer][static_cast<size_t>(column)]);
                            points.push_back(D2D1::Point2F(x, yBase));
                        }

                        if (hasWater)
                        {
                            ID2D1PathGeometry* geometry = nullptr;
                            ID2D1GeometrySink* sink = nullptr;
                            if (SUCCEEDED(g_app.d2dFactory->CreatePathGeometry(&geometry)) && geometry &&
                                SUCCEEDED(geometry->Open(&sink)) && sink)
                            {
                                sink->BeginFigure(points.front(), D2D1_FIGURE_BEGIN_FILLED);
                                sink->AddLines(points.data() + 1, static_cast<UINT32>(points.size() - 1));
                                sink->EndFigure(D2D1_FIGURE_END_CLOSED);
                                sink->Close();
                                g_app.snowRenderTarget->FillGeometry(geometry, g_app.rainBrush);
                            }
                            SafeRelease(sink);
                            SafeRelease(geometry);
                        }

                        start = end + 1;
                    }
                }
            };

            if (g_app.snowRenderTarget && g_app.snowBrush && g_app.flakeBrush)
            {
                g_app.snowRenderTarget->BeginDraw();
                if (data->snowEnabled)
                {
                    drawBottomSnowPile();
                    drawTextSnowCaps();

                    for (const auto& flake : data->snowflakes)
                    {
                        const float alpha = std::clamp(flake.alpha, 0.1f, 1.0f);
                        g_app.flakeBrush->SetOpacity(alpha);
                        if (flake.source == OverlayWindowData::SnowflakeSource::TextSlide)
                        {
                            D2D1_MATRIX_3X2_F originalTransform{};
                            g_app.snowRenderTarget->GetTransform(&originalTransform);
                            g_app.snowRenderTarget->SetTransform(
                                D2D1::Matrix3x2F::Rotation(flake.rotation * 57.29578f, D2D1::Point2F(flake.x, flake.y)) *
                                originalTransform);
                            const auto& lobes = flake.lobes.empty() ? flake.lobes : flake.lobes;
                            if (lobes.empty())
                            {
                                const D2D1_ELLIPSE ellipse = D2D1::Ellipse(
                                    D2D1::Point2F(flake.x, flake.y),
                                    static_cast<float>(flake.radius),
                                    static_cast<float>(flake.radius) * 0.78f);
                                g_app.snowRenderTarget->FillEllipse(ellipse, g_app.flakeBrush);
                            }
                            else
                            {
                                for (const auto& lobe : lobes)
                                {
                                    g_app.flakeBrush->SetOpacity(std::clamp(flake.alpha * lobe.opacity, 0.18f, 1.0f));
                                    const D2D1_ELLIPSE ellipse = D2D1::Ellipse(
                                        D2D1::Point2F(flake.x + lobe.offsetX, flake.y + lobe.offsetY),
                                        lobe.radiusX,
                                        lobe.radiusY);
                                    g_app.snowRenderTarget->FillEllipse(ellipse, g_app.flakeBrush);
                                }
                            }
                            g_app.snowRenderTarget->SetTransform(originalTransform);
                            g_app.flakeBrush->SetOpacity(alpha);
                        }
                        else
                        {
                            const D2D1_ELLIPSE ellipse = D2D1::Ellipse(
                                D2D1::Point2F(flake.x, flake.y),
                                static_cast<float>(flake.radius),
                                static_cast<float>(flake.radius));
                            g_app.snowRenderTarget->FillEllipse(ellipse, g_app.flakeBrush);
                        }
                    }
                    g_app.flakeBrush->SetOpacity(0.93f);
                }
                else if (data->rainEnabled && g_app.rainBrush && g_app.rainDropBrush)
                {
                    drawBottomRainPool();
                    drawTextRainCaps();

                    for (const auto& drop : data->rainDrops)
                    {
                        g_app.rainDropBrush->SetOpacity(std::clamp(drop.alpha, 0.15f, 1.0f));
                        const D2D1_POINT_2F startPoint = D2D1::Point2F(drop.x, drop.y);
                        const D2D1_POINT_2F endPoint = D2D1::Point2F(drop.x - drop.vx * 0.03f, drop.y - drop.length);
                        g_app.snowRenderTarget->DrawLine(startPoint, endPoint, g_app.rainDropBrush, drop.fromFlow ? 2.4f : 1.6f);
                    }
                    g_app.rainDropBrush->SetOpacity(0.72f);
                }

                const HRESULT endHr = g_app.snowRenderTarget->EndDraw();
                if (endHr == D2DERR_RECREATE_TARGET)
                {
                    SafeRelease(g_app.snowBrush);
                    SafeRelease(g_app.flakeBrush);
                    SafeRelease(g_app.rainBrush);
                    SafeRelease(g_app.rainDropBrush);
                    SafeRelease(g_app.snowRenderTarget);
                }
            }
        }

        BitBlt(hdc, 0, 0, rect.right - rect.left, rect.bottom - rect.top, bufferDc, 0, 0, SRCCOPY);
        SelectObject(bufferDc, oldBitmap);
        DeleteObject(bufferBitmap);
        DeleteDC(bufferDc);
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
        g_app.activeVisual.fontSizePercent,
        false };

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
    g_app.overlayStartEscapeDown = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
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
    if (ShouldDismissCurrentReminderByEscape())
    {
        DestroyOverlayWindows();
        return;
    }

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

void PopulateWeatherControl(HWND hwnd, const ReminderConfig& config)
{
    HWND effectCombo = GetDlgItem(hwnd, IDC_EFFECT_COMBO);
    if (!effectCombo)
    {
        return;
    }

    SendMessageW(effectCombo, CB_RESETCONTENT, 0, 0);
    SendMessageW(effectCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"\u5173\u95ed"));
    SendMessageW(effectCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"\u4e0b\u96ea"));
    SendMessageW(effectCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"\u4e0b\u96e8"));

    int selectedIndex = 0;
    if (config.weatherEffect == WeatherEffect::Snow)
    {
        selectedIndex = 1;
    }
    else if (config.weatherEffect == WeatherEffect::Rain)
    {
        selectedIndex = 2;
    }
    SendMessageW(effectCombo, CB_SETCURSEL, selectedIndex, 0);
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
    PopulateWeatherControl(hwnd, config);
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

    CreateWindowW(L"STATIC", L"\u5929\u6c14\u6548\u679c", labelStyle, 20, 172, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 168, 240, 220, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_EFFECT_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u4e2d\u6587\u5b57\u4f53", labelStyle, 20, 210, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 206, 240, 220, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CHINESE_FONT_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u82f1\u6587\u5b57\u4f53", labelStyle, 20, 248, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 244, 240, 220, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ENGLISH_FONT_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u5b57\u4f53\u5927\u5c0f\uff08%\uff09", labelStyle, 20, 286, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 282, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_FONT_SIZE_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"Code Red \u95ea\u70c1\u5468\u671f\uff08\u6beb\u79d2\uff09", labelStyle, 20, 324, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 320, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CODERED_FLASH_MS_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"Code Red \u95ea\u70c1\u6b21\u6570", labelStyle, 20, 362, 240, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"EDIT", L"", editStyle, 270, 358, 120, 24, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CODERED_FLASH_COUNT_EDIT)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"Code Red \u663e\u793a\u5c4f\u5e55", labelStyle, 20, 400, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 396, 240, 220, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CODERED_MONITOR_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u7f51\u5361\u9009\u62e9\u6a21\u5f0f", labelStyle, 20, 438, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 434, 240, 220, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ADAPTER_MODE_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u624b\u52a8\u7f51\u5361", labelStyle, 20, 476, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"COMBOBOX", L"", comboStyle, 150, 472, 240, 260, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_ADAPTER_COMBO)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u9876\u90e8\u989c\u8272", labelStyle, 20, 514, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"", buttonStyle, 130, 510, 110, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TOP_COLOR_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"STATIC", L"", previewStyle, 255, 510, 40, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TOP_COLOR_PREVIEW)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u5e95\u90e8\u989c\u8272", labelStyle, 20, 552, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"", buttonStyle, 130, 548, 110, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BOTTOM_COLOR_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"STATIC", L"", previewStyle, 255, 548, 40, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BOTTOM_COLOR_PREVIEW)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u6587\u5b57\u989c\u8272", labelStyle, 20, 590, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"", buttonStyle, 130, 586, 110, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_COLOR_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"STATIC", L"", previewStyle, 255, 586, 40, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEXT_COLOR_PREVIEW)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u63a8\u8350\u914d\u8272", labelStyle, 20, 628, 100, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u62a4\u773c\u7eff", buttonStyle, 120, 624, 70, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PRESET_GREEN)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u6e05\u723d\u84dd", buttonStyle, 195, 624, 70, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PRESET_BLUE)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u6696\u6a59", buttonStyle, 270, 624, 55, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PRESET_WARM)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u6df1\u7070", buttonStyle, 330, 624, 55, 28, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PRESET_DARK)), g_app.instance, nullptr);

    CreateWindowW(L"STATIC", L"\u63d0\u9192\u6587\u6848", labelStyle, 20, 662, 120, 20, hwnd, nullptr, g_app.instance, nullptr);
    CreateWindowW(
        L"EDIT",
        L"",
        WS_CHILD | WS_VISIBLE | WS_BORDER | ES_LEFT | ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL,
        20,
        688,
        370,
        95,
        hwnd,
        reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_MESSAGE_EDIT)),
        g_app.instance,
        nullptr);

    CreateWindowW(L"BUTTON", L"\u4fdd\u5b58", buttonStyle, 20, 796, 90, 32, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_SAVE_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u53d6\u6d88", buttonStyle, 120, 796, 90, 32, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CANCEL_BUTTON)), g_app.instance, nullptr);
    CreateWindowW(L"BUTTON", L"\u7acb\u5373\u6d4b\u8bd5", buttonStyle, 300, 796, 90, 32, hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_TEST_BUTTON)), g_app.instance, nullptr);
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

    HWND effectCombo = GetDlgItem(hwnd, IDC_EFFECT_COMBO);
    const LRESULT effectIndex = effectCombo ? SendMessageW(effectCombo, CB_GETCURSEL, 0, 0) : CB_ERR;
    if (!effectCombo || effectIndex == CB_ERR)
    {
        MessageBoxW(hwnd, L"\u8bf7\u9009\u62e9\u5929\u6c14\u6548\u679c\u3002", L"ReminderApp", MB_OK | MB_ICONWARNING);
        return false;
    }
    config.weatherEffect = (effectIndex == 1) ? WeatherEffect::Snow :
        (effectIndex == 2) ? WeatherEffect::Rain : WeatherEffect::None;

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
        970,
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
        SafeRelease(g_app.snowBrush);
        SafeRelease(g_app.flakeBrush);
        SafeRelease(g_app.rainBrush);
        SafeRelease(g_app.rainDropBrush);
        SafeRelease(g_app.snowRenderTarget);
        SafeRelease(g_app.d2dFactory);
        CloseBroadcastSocket();
        if (g_app.settingsWindow && IsWindow(g_app.settingsWindow))
        {
            DestroyWindow(g_app.settingsWindow);
        }
        if (g_app.highResolutionTimerEnabled)
        {
            timeEndPeriod(1);
            g_app.highResolutionTimerEnabled = false;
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
    if (timeBeginPeriod(1) == TIMERR_NOERROR)
    {
        g_app.highResolutionTimerEnabled = true;
    }
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &g_app.d2dFactory)))
    {
        if (g_app.highResolutionTimerEnabled)
        {
            timeEndPeriod(1);
            g_app.highResolutionTimerEnabled = false;
        }
        MessageBoxW(nullptr, L"Direct2D \u521d\u59cb\u5316\u5931\u8d25\u3002", L"ReminderApp", MB_OK | MB_ICONERROR);
        return 1;
    }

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
        SafeRelease(g_app.d2dFactory);
        if (g_app.highResolutionTimerEnabled)
        {
            timeEndPeriod(1);
            g_app.highResolutionTimerEnabled = false;
        }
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
        SafeRelease(g_app.d2dFactory);
        if (g_app.highResolutionTimerEnabled)
        {
            timeEndPeriod(1);
            g_app.highResolutionTimerEnabled = false;
        }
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

    SafeRelease(g_app.snowBrush);
    SafeRelease(g_app.flakeBrush);
    SafeRelease(g_app.rainBrush);
    SafeRelease(g_app.rainDropBrush);
    SafeRelease(g_app.snowRenderTarget);
    SafeRelease(g_app.d2dFactory);

    return static_cast<int>(msg.wParam);
}
