#include "WindowStyle.h"

namespace {
    HWND g_unityHwnd = nullptr;
    WNDPROC g_originalWndProc = nullptr;
    bool g_borderlessEnabled = false;


    LONG_PTR g_savedStyle = 0;
    LONG_PTR g_savedExStyle = 0;
    RECT g_savedWindowRect = { 0 };

    LRESULT CALLBACK CustomWndProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
        if (g_borderlessEnabled && uMsg == WM_STYLECHANGING && wParam == GWL_STYLE) {
            STYLESTRUCT* ss = reinterpret_cast<STYLESTRUCT*>(lParam);
            ss->styleNew &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_BORDER | WS_DLGFRAME | WS_OVERLAPPEDWINDOW);
            ss->styleNew |= WS_POPUP;
        }
        return CallWindowProc(g_originalWndProc, hwnd, uMsg, wParam, lParam);
    }

    HWND GetTargetGameWindow() {
        HWND fg = GetForegroundWindow();
        if (!fg) return nullptr;

        DWORD pid = 0;
        GetWindowThreadProcessId(fg, &pid);
        if (pid != GetCurrentProcessId()) return nullptr;

        HWND root = GetAncestor(fg, GA_ROOT);
        return root ? root : fg;
    }

    void ToggleNoborder(HWND hwnd) {
        if (!hwnd) return;


        if (g_unityHwnd != hwnd) {
            if (g_originalWndProc && IsWindow(g_unityHwnd)) {
                SetWindowLongPtr(g_unityHwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(g_originalWndProc));
            }
            g_unityHwnd = hwnd;
            g_originalWndProc = reinterpret_cast<WNDPROC>(
                SetWindowLongPtr(hwnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(CustomWndProc))
                );
            g_borderlessEnabled = false;
        }

        if (!g_borderlessEnabled) {

            g_savedStyle = GetWindowLongPtr(hwnd, GWL_STYLE);
            g_savedExStyle = GetWindowLongPtr(hwnd, GWL_EXSTYLE);
            GetWindowRect(hwnd, &g_savedWindowRect);


            RECT clientRect = { 0 };
            GetClientRect(hwnd, &clientRect);
            int clientWidth = clientRect.right - clientRect.left;
            int clientHeight = clientRect.bottom - clientRect.top;


            POINT clientTopLeft = { 0, 0 };
            ClientToScreen(hwnd, &clientTopLeft);

            g_borderlessEnabled = true;


            LONG_PTR style = g_savedStyle;
            style &= ~(WS_CAPTION | WS_THICKFRAME | WS_MINIMIZEBOX | WS_MAXIMIZEBOX | WS_SYSMENU | WS_BORDER | WS_DLGFRAME | WS_OVERLAPPEDWINDOW);
            style |= (WS_POPUP | WS_VISIBLE);
            SetWindowLongPtr(hwnd, GWL_STYLE, style);

            LONG_PTR exStyle = g_savedExStyle;
            exStyle &= ~(WS_EX_DLGMODALFRAME | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE | WS_EX_WINDOWEDGE);
            SetWindowLongPtr(hwnd, GWL_EXSTYLE, exStyle);


            SetWindowPos(
                hwnd,
                nullptr,
                clientTopLeft.x,
                clientTopLeft.y,
                clientWidth,
                clientHeight,
                SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW
            );
        }
        else {

            g_borderlessEnabled = false;

            SetWindowLongPtr(hwnd, GWL_STYLE, g_savedStyle);
            SetWindowLongPtr(hwnd, GWL_EXSTYLE, g_savedExStyle);

            SetWindowPos(
                hwnd,
                nullptr,
                g_savedWindowRect.left,
                g_savedWindowRect.top,
                g_savedWindowRect.right - g_savedWindowRect.left,
                g_savedWindowRect.bottom - g_savedWindowRect.top,
                SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_FRAMECHANGED | SWP_SHOWWINDOW
            );
        }
    }
}

DWORD WINAPI WindowStyle(LPVOID lpParam) {
    bool isPressed = false;

    while (true) {
        bool escDown = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
        bool wDown = (GetAsyncKeyState('W') & 0x8000) != 0;

        if (escDown && wDown) {
            if (!isPressed) {
                isPressed = true;
                HWND target = GetTargetGameWindow();
                if (target) {
                    ToggleNoborder(target);
                }
            }
        }
        else {
            isPressed = false;
        }

        Sleep(30);
    }

    return 0;
}

namespace {
    struct AutoStartWindowStyle {
        AutoStartWindowStyle() {
            HANDLE hThread = CreateThread(nullptr, 0, WindowStyle, nullptr, 0, nullptr);
            if (hThread) {
                CloseHandle(hThread);
            }
        }
    };

    static AutoStartWindowStyle g_autoStartInstance;
}