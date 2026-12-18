// Language: C++20, file: src/main.cpp, target: Windows 10/11, MSVC
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <winhttp.h>
#include <shellapi.h>
#include <commctrl.h>
#include <filesystem>
#include <fstream>
#include <regex>
#include <string>
#include <vector>
#include <memory>
#include <thread>
#include <stdexcept>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")

namespace {
constexpr wchar_t kClassName[] = L"PopkaLauncherWindow";
constexpr wchar_t kManifestUrl[] = L"https://piston-meta.mojang.com/mc/game/version_manifest_v2.json";
constexpr UINT kManifestReady = WM_APP + 1;
constexpr int ID_FILTER = 1001, ID_SEARCH = 1002, ID_LIST = 1003;
constexpr int ID_SAVE = 1004, ID_OPEN = 1005, ID_STATUS = 1006;

struct Version {
    std::string id;
    std::string type;
    std::string released;
};

HWND g_window{}, g_filter{}, g_search{}, g_list{}, g_status{};
std::vector<Version> g_versions, g_visible;

std::wstring widen(const std::string& value) {
    if (value.empty()) return {};
    const int size = MultiByteToWideChar(CP_UTF8, 0, value.data(),
        static_cast<int>(value.size()), nullptr, 0);
    std::wstring result(size, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), static_cast<int>(value.size()),
        result.data(), size);
    return result;
}

std::string download_manifest() {
    URL_COMPONENTS parts{};
    parts.dwStructSize = sizeof(parts);
    parts.dwSchemeLength = parts.dwHostNameLength = parts.dwUrlPathLength = DWORD(-1);
    if (!WinHttpCrackUrl(kManifestUrl, 0, 0, &parts))
        throw std::runtime_error("Invalid Mojang manifest URL");

    std::wstring host(parts.lpszHostName, parts.dwHostNameLength);
    std::wstring path(parts.lpszUrlPath, parts.dwUrlPathLength);
    if (parts.dwExtraInfoLength)
        path.append(parts.lpszExtraInfo, parts.dwExtraInfoLength);

    HINTERNET session = WinHttpOpen(L"PopkaLauncher/2.0",
        WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
        WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) throw std::runtime_error("WinHttpOpen failed");
    auto close_session = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>(
        session, WinHttpCloseHandle);

    HINTERNET connection = WinHttpConnect(session, host.c_str(), parts.nPort, 0);
    if (!connection) throw std::runtime_error("Could not connect to Mojang");
    auto close_connection = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>(
        connection, WinHttpCloseHandle);

    HINTERNET request = WinHttpOpenRequest(connection, L"GET", path.c_str(),
        nullptr, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
        parts.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
    if (!request) throw std::runtime_error("Could not create HTTP request");
    auto close_request = std::unique_ptr<void, decltype(&WinHttpCloseHandle)>(
        request, WinHttpCloseHandle);

    if (!WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
        WINHTTP_NO_REQUEST_DATA, 0, 0, 0) || !WinHttpReceiveResponse(request, nullptr))
        throw std::runtime_error("Mojang request failed");

    DWORD status = 0, status_size = sizeof(status);
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX, &status, &status_size, WINHTTP_NO_HEADER_INDEX);
    if (status != 200) throw std::runtime_error("Mojang returned HTTP " + std::to_string(status));

    std::string body;
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request, &available))
            throw std::runtime_error("Failed reading manifest");
        if (!available) break;
        const auto offset = body.size();
        body.resize(offset + available);
        DWORD read = 0;
        if (!WinHttpReadData(request, body.data() + offset, available, &read))
            throw std::runtime_error("Failed downloading manifest data");
        body.resize(offset + read);
    }
    return body;
}

std::string json_field(const std::string& object, const char* field) {
    const std::regex pattern(std::string("\"") + field + "\"\\s*:\\s*\"([^\"]*)\"");
    std::smatch match;
    return std::regex_search(object, match, pattern) ? match[1].str() : "";
}

std::vector<Version> parse_versions(const std::string& json) {
    std::vector<Version> result;
    // Each version record starts with id, type, url, time and releaseTime.
    // Match these adjacent top-level fields without trying to parse nested JSON objects.
    const std::regex record_pattern(
        R"json("id"\s*:\s*"([^"]+)"\s*,\s*"type"\s*:\s*"([^"]+)"\s*,\s*"url"\s*:\s*"[^"]+"\s*,\s*"time"\s*:\s*"[^"]+"\s*,\s*"releaseTime"\s*:\s*"([^"]+)")json");
    for (std::sregex_iterator it(json.begin(), json.end(), record_pattern), end; it != end; ++it) {
        result.push_back(Version{(*it)[1].str(), (*it)[2].str(), (*it)[3].str()});
    }
    return result;
}

std::wstring selected_version() {
    const int index = static_cast<int>(SendMessageW(g_list, LB_GETCURSEL, 0, 0));
    if (index == LB_ERR || index >= static_cast<int>(g_visible.size())) return {};
    return widen(g_visible[index].id);
}

std::filesystem::path profile_directory() {
    wchar_t appdata[MAX_PATH]{};
    const DWORD length = GetEnvironmentVariableW(L"APPDATA", appdata, MAX_PATH);
    auto base = length && length < MAX_PATH
        ? std::filesystem::path(appdata) : std::filesystem::temp_directory_path();
    auto directory = base / L"PopkaLauncher";
    std::filesystem::create_directories(directory);
    return directory;
}

void set_status(const std::wstring& value) {
    SetWindowTextW(g_status, value.c_str());
}

void refresh_list() {
    SendMessageW(g_list, LB_RESETCONTENT, 0, 0);
    g_visible.clear();
    wchar_t type[32]{}, query[128]{};
    GetWindowTextW(g_filter, type, 32);
    GetWindowTextW(g_search, query, 128);
    const std::wstring filter(type), needle(query);
    for (const auto& version : g_versions) {
        const auto id = widen(version.id);
        if (filter != widen(version.type)) continue;
        if (!needle.empty() && id.find(needle) == std::wstring::npos) continue;
        g_visible.push_back(version);
        const auto line = id + L"    |    " + widen(version.released.substr(0, 10));
        SendMessageW(g_list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(line.c_str()));
    }
}

void save_profile() {
    const auto version = selected_version();
    if (version.empty()) {
        MessageBoxW(g_window, L"Select a Minecraft version first.", L"Popka Launcher", MB_OK | MB_ICONINFORMATION);
        return;
    }
    std::wofstream file(profile_directory() / L"profiles.txt", std::ios::app);
    if (!file) {
        MessageBoxW(g_window, L"Could not save profile.", L"Popka Launcher", MB_OK | MB_ICONERROR);
        return;
    }
    file << version << L" | vanilla\n";
    set_status(L"Saved profile: " + version);
}

void open_official_launcher() {
    const auto version = selected_version();
    if (version.empty()) {
        MessageBoxW(g_window, L"Select a Minecraft version first.", L"Popka Launcher", MB_OK | MB_ICONINFORMATION);
        return;
    }
    const auto result = reinterpret_cast<INT_PTR>(ShellExecuteW(
        g_window, L"open", L"minecraft://", nullptr, nullptr, SW_SHOWNORMAL));
    if (result <= 32) {
        MessageBoxW(g_window, L"Could not open the official Minecraft Launcher. Is it installed?",
                    L"Popka Launcher", MB_OK | MB_ICONERROR);
        return;
    }
    set_status(L"Opened official launcher. Select version " + version + L" there.");
}

void create_controls(HWND window) {
    HFONT font = static_cast<HFONT>(GetStockObject(DEFAULT_GUI_FONT));
    auto label = [&](const wchar_t* text, int x, int y, int w, int h) {
        HWND control = CreateWindowW(L"STATIC", text, WS_CHILD | WS_VISIBLE,
            x, y, w, h, window, nullptr, nullptr, nullptr);
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    };
    label(L"POPKA  /  MINECRAFT JAVA EDITION", 24, 20, 440, 34);
    label(L"Version channel:", 24, 70, 110, 24);

    g_filter = CreateWindowW(L"COMBOBOX", nullptr, WS_CHILD | WS_VISIBLE | CBS_DROPDOWNLIST,
        140, 66, 180, 220, window, reinterpret_cast<HMENU>(ID_FILTER), nullptr, nullptr);
    for (const wchar_t* item : {L"release", L"snapshot", L"old_beta", L"old_alpha"})
        SendMessageW(g_filter, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(item));
    SendMessageW(g_filter, CB_SETCURSEL, 0, 0);

    label(L"Search:", 350, 70, 60, 24);
    g_search = CreateWindowW(L"EDIT", nullptr, WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL,
        410, 66, 280, 25, window, reinterpret_cast<HMENU>(ID_SEARCH), nullptr, nullptr);

    g_list = CreateWindowW(L"LISTBOX", nullptr, WS_CHILD | WS_VISIBLE | WS_BORDER |
        LBS_NOTIFY | WS_VSCROLL | LBS_NOINTEGRALHEIGHT,
        24, 108, 666, 390, window, reinterpret_cast<HMENU>(ID_LIST), nullptr, nullptr);

    CreateWindowW(L"BUTTON", L"Save profile", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        24, 520, 130, 34, window, reinterpret_cast<HMENU>(ID_SAVE), nullptr, nullptr);
    CreateWindowW(L"BUTTON", L"Open Minecraft Launcher", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        166, 520, 210, 34, window, reinterpret_cast<HMENU>(ID_OPEN), nullptr, nullptr);
    g_status = CreateWindowW(L"STATIC", L"Loading Mojang version manifest...",
        WS_CHILD | WS_VISIBLE, 24, 570, 660, 24, window,
        reinterpret_cast<HMENU>(ID_STATUS), nullptr, nullptr);

    for (HWND control : {g_filter, g_search, g_list,
        GetDlgItem(window, ID_SAVE), GetDlgItem(window, ID_OPEN), g_status})
        SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
}

LRESULT CALLBACK window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    switch (message) {
    case WM_CREATE:
        g_window = window;
        create_controls(window);
        std::thread([] {
            try {
                auto* versions = new std::vector<Version>(parse_versions(download_manifest()));
                PostMessageW(g_window, kManifestReady, 0, reinterpret_cast<LPARAM>(versions));
            } catch (const std::exception& error) {
                auto* message = new std::wstring(L"Could not load version list: " + widen(error.what()));
                PostMessageW(g_window, kManifestReady, 1, reinterpret_cast<LPARAM>(message));
            }
        }).detach();
        return 0;
    case WM_COMMAND:
        switch (LOWORD(wparam)) {
        case ID_FILTER:
            if (HIWORD(wparam) == CBN_SELCHANGE) refresh_list();
            return 0;
        case ID_SEARCH:
            if (HIWORD(wparam) == EN_CHANGE) refresh_list();
            return 0;
        case ID_SAVE: save_profile(); return 0;
        case ID_OPEN: open_official_launcher(); return 0;
        }
        break;
    case kManifestReady:
        if (wparam == 0) {
            std::unique_ptr<std::vector<Version>> versions(reinterpret_cast<std::vector<Version>*>(lparam));
            g_versions = std::move(*versions);
            refresh_list();
            set_status(L"Loaded " + std::to_wstring(g_versions.size()) + L" versions from Mojang");
        } else {
            std::unique_ptr<std::wstring> error(reinterpret_cast<std::wstring*>(lparam));
            set_status(*error);
            MessageBoxW(window, error->c_str(), L"Popka Launcher", MB_OK | MB_ICONERROR);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int show_command) {
    INITCOMMONCONTROLSEX controls{sizeof(controls), ICC_STANDARD_CLASSES};
    InitCommonControlsEx(&controls);
    WNDCLASSW window_class{};
    window_class.lpfnWndProc = window_proc;
    window_class.hInstance = instance;
    window_class.lpszClassName = kClassName;
    window_class.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    window_class.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    window_class.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    if (!RegisterClassW(&window_class)) return 1;

    HWND window = CreateWindowExW(0, kClassName, L"Popka Launcher",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 740, 660,
        nullptr, nullptr, instance, nullptr);
    if (!window) return 1;
    ShowWindow(window, show_command);
    UpdateWindow(window);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
    return static_cast<int>(message.wParam);
}
