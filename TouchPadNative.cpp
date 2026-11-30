#include <windows.h>
#include <algorithm>
#include <atomic>
#include <stdexcept>
#include <cmath>
#include <mutex>
#include <thread>
#include "UxpAddon.h"

namespace {
constexpr UINT_PTR TimerId = 1;
constexpr int HotkeyId = 51;
constexpr wchar_t WindowClass[] = L"PhotoshopTouchPadNativeOverlay";
struct Settings { int sensitivity = 100, response = 100, step = 1, idle = 5000, mouseHold = 650; };
std::mutex settingsLock;
Settings settings;
std::mutex lifecycle;
std::thread worker;
HANDLE stopEvent;
HMODULE module;
HWND overlay, photoshop;
HHOOK mouseHook;
UINT32 pointerId;
bool held, paused, mousePass, penMode, mouseSeen;
DWORD lastMouse, lastPen;
POINT origin, sent;
double filteredX, filteredY;
std::atomic<int> state{0}; // 0 stopped, 1 waiting, 2 mouse, 3 pen, 4 paused, 5 error

Settings ReadSettings()
{
    std::lock_guard<std::mutex> guard(settingsLock);
    return settings;
}

bool IsPhotoshopWindow(HWND window)
{
    DWORD pid = 0;
    if (window) GetWindowThreadProcessId(window, &pid);
    return pid == GetCurrentProcessId() && window != overlay;
}

bool KeyDown(int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; }

void Transparent(bool enabled)
{
    const auto previous = GetWindowLongPtrW(overlay, GWL_EXSTYLE);
    const auto next = enabled ? previous | WS_EX_TRANSPARENT : previous & ~WS_EX_TRANSPARENT;
    if (next != previous) SetWindowLongPtrW(overlay, GWL_EXSTYLE, next);
}

bool Send(POINT point, DWORD flags)
{
    INPUT input{};
    input.type = INPUT_MOUSE;
    input.mi.dwFlags = flags;
    if (flags & MOUSEEVENTF_ABSOLUTE)
    {
        const int width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        const int height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (width <= 0 || height <= 0) return false;
        input.mi.dx = static_cast<LONG>(((point.x - GetSystemMetrics(SM_XVIRTUALSCREEN)) * 65536LL + 32768) / width);
        input.mi.dy = static_cast<LONG>(((point.y - GetSystemMetrics(SM_YVIRTUALSCREEN)) * 65536LL + 32768) / height);
    }
    return SendInput(1, &input, sizeof(input)) == 1;
}

bool Move(POINT point)
{
    return GetForegroundWindow() == photoshop && GetAncestor(WindowFromPoint(point), GA_ROOT) == photoshop &&
        Send(point, MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK);
}

void EndStroke()
{
    if (held && Send({}, MOUSEEVENTF_LEFTUP)) held = false;
    pointerId = 0;
    lastPen = GetTickCount();
    Transparent(mousePass);
}

void Track(POINT point, bool ending)
{
    const auto config = ReadSettings();
    const double weight = ending ? 1.0 : config.response / 100.0;
    filteredX += (point.x - filteredX) * weight;
    filteredY += (point.y - filteredY) * weight;
    POINT next{origin.x + std::lround((filteredX - origin.x) / config.step) * config.step,
        origin.y + std::lround((filteredY - origin.y) / config.step) * config.step};
    const auto dx = next.x - sent.x, dy = next.y - sent.y;
    const int threshold = (100 - config.sensitivity) / 10;
    if ((dx || dy) && (ending || dx * dx + dy * dy >= threshold * threshold) && Move(next)) sent = next;
}

LRESULT CALLBACK MouseHook(int code, WPARAM message, LPARAM data)
{
    if (code == HC_ACTION && overlay && !pointerId && IsWindowVisible(overlay) && GetForegroundWindow() == photoshop)
    {
        const auto& input = *reinterpret_cast<const MSLLHOOKSTRUCT*>(data);
        if (!(input.flags & LLMHF_INJECTED) && (input.dwExtraInfo & 0xFFFFFF00u) != 0xFF515700u)
        {
            lastMouse = GetTickCount();
            mouseSeen = mousePass = true;
            penMode = false;
            Transparent(true);
        }
    }
    return CallNextHookEx(mouseHook, code, message, data);
}

void UpdateOverlay()
{
    const HWND front = GetForegroundWindow();
    if (!IsPhotoshopWindow(front) || paused)
    {
        if (pointerId || held) EndStroke();
        ShowWindow(overlay, SW_HIDE);
        state = paused ? 4 : 1;
        return;
    }
    if (front != photoshop)
    {
        if (pointerId || held) EndStroke();
        photoshop = front;
        mouseSeen = mousePass = false;
        Transparent(false);
    }
    if (pointerId) return;
    RECT bounds{};
    if (!GetWindowRect(photoshop, &bounds)) return;
    RECT current{};
    GetWindowRect(overlay, &current);
    if (!EqualRect(&bounds, &current) || !IsWindowVisible(overlay))
        SetWindowPos(overlay, HWND_TOPMOST, bounds.left, bounds.top, bounds.right - bounds.left,
            bounds.bottom - bounds.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
    const auto config = ReadSettings();
    const DWORD now = GetTickCount();
    if (penMode && now - lastPen >= static_cast<DWORD>(config.idle)) penMode = false;
    mousePass = (mouseSeen && (now - lastMouse < static_cast<DWORD>(config.mouseHold) ||
        KeyDown(VK_LBUTTON) || KeyDown(VK_RBUTTON) || KeyDown(VK_MBUTTON))) ||
        KeyDown(VK_SPACE) || KeyDown(VK_MENU) || KeyDown('Z');
    Transparent(mousePass);
    state = penMode ? 3 : 2;
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (message == WM_PAINT)
    {
        PAINTSTRUCT paint{};
        BeginPaint(window, &paint);
        EndPaint(window, &paint);
        return 0;
    }
    if (message == WM_TIMER && wp == TimerId) { UpdateOverlay(); return 0; }
    if (message == WM_HOTKEY && wp == HotkeyId) { paused = !paused; UpdateOverlay(); return 0; }
    if (message == WM_POINTERCAPTURECHANGED && pointerId && GET_POINTERID_WPARAM(wp) == pointerId)
    { EndStroke(); return 0; }
    if (message == WM_POINTERDOWN || message == WM_POINTERUPDATE || message == WM_POINTERUP)
    {
        const auto id = GET_POINTERID_WPARAM(wp);
        POINT point{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
        if (message == WM_POINTERDOWN && !pointerId && GetForegroundWindow() == photoshop)
        {
            POINTER_INPUT_TYPE type;
            if (!GetPointerType(id, &type) || (type != PT_TOUCH && type != PT_PEN))
                return DefWindowProcW(window, message, wp, lp);
            pointerId = id;
            mouseSeen = mousePass = false;
            penMode = true;
            state = 3;
            origin = sent = point;
            filteredX = point.x;
            filteredY = point.y;
            Transparent(true);
            held = Move(point) && Send(point, MOUSEEVENTF_LEFTDOWN);
            if (!held) EndStroke();
        }
        else if (pointerId && id == pointerId)
        {
            if (held) Track(point, message == WM_POINTERUP);
            if (message == WM_POINTERUP) EndStroke();
        }
        return 0;
    }
    return DefWindowProcW(window, message, wp, lp);
}

void Run()
{
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    WNDCLASSW wc{};
    wc.hInstance = module;
    wc.lpfnWndProc = WindowProc;
    wc.lpszClassName = WindowClass;
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
    if (!RegisterClassW(&wc)) { state = 5; return; }
    overlay = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        WindowClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, module, nullptr);
    if (overlay && SetLayeredWindowAttributes(overlay, 0, 3, LWA_ALPHA))
    {
        mouseHook = SetWindowsHookExW(WH_MOUSE_LL, MouseHook, module, 0);
        if (mouseHook && SetTimer(overlay, TimerId, 15, nullptr))
        {
            RegisterHotKey(overlay, HotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, VK_F8);
            MSG message{};
            while (MsgWaitForMultipleObjects(1, &stopEvent, FALSE, INFINITE, QS_ALLINPUT) == WAIT_OBJECT_0 + 1)
            {
                while (WaitForSingleObject(stopEvent, 0) == WAIT_TIMEOUT && PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
                {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            }
            EndStroke();
            UnregisterHotKey(overlay, HotkeyId);
            KillTimer(overlay, TimerId);
        }
        else state = 5;
    }
    else state = 5;
    if (mouseHook) UnhookWindowsHookEx(mouseHook);
    mouseHook = nullptr;
    if (overlay) DestroyWindow(overlay);
    overlay = photoshop = nullptr;
    pointerId = 0;
    held = paused = mousePass = penMode = mouseSeen = false;
    UnregisterClassW(WindowClass, module);
}

void Stop()
{
    std::lock_guard<std::mutex> guard(lifecycle);
    if (worker.joinable())
    {
        SetEvent(stopEvent);
        worker.join();
        CloseHandle(stopEvent);
        stopEvent = nullptr;
    }
    state = 0;
}

void Start()
{
    std::lock_guard<std::mutex> guard(lifecycle);
    if (worker.joinable() && state != 5) return;
    if (worker.joinable()) { worker.join(); CloseHandle(stopEvent); }
    stopEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!stopEvent) { state = 5; return; }
    state = 1;
    try { worker = std::thread(Run); }
    catch (...) { CloseHandle(stopEvent); stopEvent = nullptr; state = 5; }
}

addon_value Status(addon_env env, addon_callback_info)
{
    try {
        addon_value output = nullptr;
        Check(UxpAddonApis.uxp_addon_create_int32(env, state.load(), &output));
        return output;
    } catch (...) { return CreateErrorFromException(env); }
}

addon_value Enable(addon_env env, addon_callback_info info)
{
    try { Start(); return Status(env, info); }
    catch (...) { return CreateErrorFromException(env); }
}

addon_value Disable(addon_env env, addon_callback_info info)
{
    try { Stop(); return Status(env, info); }
    catch (...) { return CreateErrorFromException(env); }
}

addon_value Configure(addon_env env, addon_callback_info info)
{
    try {
        addon_value args[5]{};
        size_t count = 5;
        Check(UxpAddonApis.uxp_addon_get_cb_info(env, info, &count, args, nullptr, nullptr));
        if (count != 5) throw std::invalid_argument("Expected five tracking settings");
        int32_t values[5]{};
        for (size_t i = 0; i < count; ++i) Check(UxpAddonApis.uxp_addon_get_value_int32(env, args[i], &values[i]));
        {
            std::lock_guard<std::mutex> guard(settingsLock);
            settings = {std::clamp(values[0], 0, 100), std::clamp(values[1], 10, 100),
                std::clamp(values[2], 1, 16), std::clamp(values[3], 100, 60000), std::clamp(values[4], 100, 2000)};
        }
        return Status(env, info);
    } catch (...) { return CreateErrorFromException(env); }
}

addon_value Init(addon_env env, addon_value exports, const addon_apis& api)
{
    try {
        GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&WindowProc), &module);
        const struct { const char* name; addon_callback function; } methods[] = {
            {"enable", Enable}, {"disable", Disable}, {"status", Status}, {"configure", Configure}};
        for (const auto& method : methods)
        {
            addon_value function = nullptr;
            Check(api.uxp_addon_create_function(env, nullptr, 0, method.function, nullptr, &function));
            Check(api.uxp_addon_set_named_property(env, exports, method.name, function));
        }
        return exports;
    } catch (...) { return CreateErrorFromException(env); }
}
void Terminate(addon_env) { try { Stop(); } catch (...) {} }
}
UXP_ADDON_INIT(Init)
UXP_ADDON_TERMINATE(Terminate)


#ifdef TOUCHPAD_SMOKE_TEST
int main()
{
    module = GetModuleHandleW(nullptr);
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        Start();
        Sleep(180);
        const int started = state.load();
        Stop();
        if (started == 0 || started == 5 || state.load() != 0) return 1;
    }
    return 0;
}
#endif
