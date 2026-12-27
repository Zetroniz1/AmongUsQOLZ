#include <windows.h>
#include <commctrl.h>
#include <thread>
#include <atomic>
#include "WindowStyle.h"
#include "hider.h"
#include "FpsLimiter.h"
#include "value.h"
#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "libMinHook.x64.lib")
HWND g_hTargetWnd = NULL;
HMODULE g_hOrigDll = NULL;
HWND g_hUnityWnd = NULL;
WNDPROC g_OrigWndProc = NULL;

std::atomic<bool> g_IsConfirming(false); 
std::atomic<bool> g_AllowClose(false);   
std::atomic<bool> g_isLocked(false);
std::atomic<bool> g_running(true);


HWND FindMainWindow() {
    struct EnumData {
        DWORD processId;
        HWND hWnd;
    } data = { GetCurrentProcessId(), nullptr };

    EnumWindows([](HWND hWnd, LPARAM lParam) -> BOOL {
        auto* pData = reinterpret_cast<EnumData*>(lParam);
        DWORD pid = 0;
        GetWindowThreadProcessId(hWnd, &pid);

        if (pid == pData->processId && GetWindow(hWnd, GW_OWNER) == nullptr && IsWindowVisible(hWnd)) {
            pData->hWnd = hWnd;
            return FALSE;
        }
        return TRUE;
        }, reinterpret_cast<LPARAM>(&data));

    return data.hWnd;
}


DWORD WINAPI MainThread(LPVOID lpParam) {
    bool comboWasPressed = false;

    while (g_running) {
        
        bool escDown = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
        bool enterDown = (GetAsyncKeyState(VK_RETURN) & 0x8000) != 0;

        if (escDown && enterDown) {
            
            if (!comboWasPressed) {
                g_isLocked = !g_isLocked;
                comboWasPressed = true;

                
                if (!g_isLocked) {
                    ClipCursor(nullptr);
                }
            }
        }
        else {
            comboWasPressed = false;
        }

        
        if (g_isLocked) {
            HWND gameHwnd = FindMainWindow();
            
            if (gameHwnd != nullptr && GetForegroundWindow() == gameHwnd) {
                RECT clientRect;
                if (GetClientRect(gameHwnd, &clientRect)) {
                    POINT topLeft = { clientRect.left, clientRect.top };
                    POINT bottomRight = { clientRect.right, clientRect.bottom };

                    
                    ClientToScreen(gameHwnd, &topLeft);
                    ClientToScreen(gameHwnd, &bottomRight);

                    RECT clipRect = { topLeft.x, topLeft.y, bottomRight.x, bottomRight.y };
                    ClipCursor(&clipRect);
                }
            }
            else {
                
                ClipCursor(nullptr);
            }
        }

        
        Sleep(15);
    }

    
    ClipCursor(nullptr);
    return 0;
}


void ConfirmExitWorker(HWND hWnd) {
    
    ClipCursor(NULL);
    ShowCursor(TRUE);

    
    int res1 = MessageBoxW(NULL, L"Exit?", L"Confirm exit (1/2)", MB_YESNO | MB_ICONQUESTION | MB_TOPMOST | MB_SETFOREGROUND);

    if (res1 == IDYES) {
        int res2 = MessageBoxW(NULL, L"EXIT?", L"Confirm exit (2/2)", MB_YESNO | MB_ICONWARNING | MB_TOPMOST | MB_SETFOREGROUND);

        if (res2 == IDYES) {
            g_AllowClose = true;
            g_IsConfirming = false;
            
            PostMessageW(hWnd, WM_CLOSE, 0, 0);
            return;
        }
    }


    g_IsConfirming = false;
}

LRESULT CALLBACK UnityWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    switch (uMsg) {

    case WM_SYSKEYDOWN: {
        if (wParam == VK_F4 && (GetKeyState(VK_MENU) & 0x8000)) {
            return 0;
        }
        break;
    }

    case WM_SYSCOMMAND: {
        if ((wParam & 0xFFF0) == SC_CLOSE) {
            if (GetKeyState(VK_MENU) & 0x8000) {
                return 0;
            }
        }
        break;
    }


    case WM_CLOSE: {

        if (g_AllowClose) {
            SetWindowLongPtrW(hWnd, GWLP_WNDPROC, (LONG_PTR)g_OrigWndProc);
            break;
        }


        bool expected = false;
        if (g_IsConfirming.compare_exchange_strong(expected, true)) {
            std::thread(ConfirmExitWorker, hWnd).detach();
        }


        return 0;
    }
    }

    return CallWindowProcW(g_OrigWndProc, hWnd, uMsg, wParam, lParam);
}

BOOL CALLBACK EnumUnityWindowsProc(HWND hwnd, LPARAM lParam) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);

    if (pid == GetCurrentProcessId() && IsWindowVisible(hwnd)) {
        wchar_t className[256];
        if (GetClassNameW(hwnd, className, 256)) {
            if (wcscmp(className, L"UnityWndClass") == 0) {
                g_hUnityWnd = hwnd;
                return FALSE;
            }
        }
    }
    return TRUE;
}

void InitUnityHook() {
    while (g_hUnityWnd == NULL) {
        EnumWindows(EnumUnityWindowsProc, 0);
        Sleep(200);
    }

    Sleep(500);
    g_OrigWndProc = (WNDPROC)SetWindowLongPtrW(g_hUnityWnd, GWLP_WNDPROC, (LONG_PTR)UnityWndProc);
}




typedef DWORD(WINAPI* tXInputGetState)(DWORD, void*);
typedef DWORD(WINAPI* tXInputSetState)(DWORD, void*);
typedef DWORD(WINAPI* tXInputGetCapabilities)(DWORD, DWORD, void*);
typedef void(WINAPI* tXInputEnable)(BOOL);
typedef DWORD(WINAPI* tXInputGetDSoundAudioDeviceGuids)(DWORD, GUID*, GUID*);
typedef DWORD(WINAPI* tXInputGetBatteryInformation)(DWORD, BYTE, void*);
typedef DWORD(WINAPI* tXInputGetKeystroke)(DWORD, DWORD, void*);
typedef DWORD(WINAPI* tXInputGetStateEx)(DWORD, void*);
typedef DWORD(WINAPI* tXInputWaitForGuideButton)(DWORD, DWORD, void*);
typedef DWORD(WINAPI* tXInputCancelGuideButtonWait)(DWORD);
typedef DWORD(WINAPI* tXInputPowerOffController)(DWORD);


tXInputGetState pXInputGetState = nullptr;
tXInputSetState pXInputSetState = nullptr;
tXInputGetCapabilities pXInputGetCapabilities = nullptr;
tXInputEnable pXInputEnable = nullptr;
tXInputGetDSoundAudioDeviceGuids pXInputGetDSoundAudioDeviceGuids = nullptr;
tXInputGetBatteryInformation pXInputGetBatteryInformation = nullptr;
tXInputGetKeystroke pXInputGetKeystroke = nullptr;
tXInputGetStateEx pXInputGetStateEx = nullptr;
tXInputWaitForGuideButton pXInputWaitForGuideButton = nullptr;
tXInputCancelGuideButtonWait pXInputCancelGuideButtonWait = nullptr;
tXInputPowerOffController pXInputPowerOffController = nullptr;

HMODULE hOriginalDll = nullptr;


void InitOriginalDll() {
    if (hOriginalDll) return;

    wchar_t sysPath[MAX_PATH];
  
    GetSystemDirectoryW(sysPath, MAX_PATH);
    wcscat_s(sysPath, L"\\xinput1_3.dll");

    hOriginalDll = LoadLibraryW(sysPath);
    if (hOriginalDll) {
        pXInputGetState = (tXInputGetState)GetProcAddress(hOriginalDll, "XInputGetState");
        pXInputSetState = (tXInputSetState)GetProcAddress(hOriginalDll, "XInputSetState");
        pXInputGetCapabilities = (tXInputGetCapabilities)GetProcAddress(hOriginalDll, "XInputGetCapabilities");
        pXInputEnable = (tXInputEnable)GetProcAddress(hOriginalDll, "XInputEnable");
        pXInputGetDSoundAudioDeviceGuids = (tXInputGetDSoundAudioDeviceGuids)GetProcAddress(hOriginalDll, "XInputGetDSoundAudioDeviceGuids");
        pXInputGetBatteryInformation = (tXInputGetBatteryInformation)GetProcAddress(hOriginalDll, "XInputGetBatteryInformation");
        pXInputGetKeystroke = (tXInputGetKeystroke)GetProcAddress(hOriginalDll, "XInputGetKeystroke");

        
        pXInputGetStateEx = (tXInputGetStateEx)GetProcAddress(hOriginalDll, (LPCSTR)100);
        pXInputWaitForGuideButton = (tXInputWaitForGuideButton)GetProcAddress(hOriginalDll, (LPCSTR)101);
        pXInputCancelGuideButtonWait = (tXInputCancelGuideButtonWait)GetProcAddress(hOriginalDll, (LPCSTR)102);
        pXInputPowerOffController = (tXInputPowerOffController)GetProcAddress(hOriginalDll, (LPCSTR)103);
    }
}


extern "C" {
    DWORD WINAPI XInputGetState(DWORD dwUserIndex, void* pState) {
        InitOriginalDll();
        return pXInputGetState ? pXInputGetState(dwUserIndex, pState) : ERROR_DEVICE_NOT_CONNECTED;
    }

    DWORD WINAPI XInputSetState(DWORD dwUserIndex, void* pVibration) {
        InitOriginalDll();
        return pXInputSetState ? pXInputSetState(dwUserIndex, pVibration) : ERROR_DEVICE_NOT_CONNECTED;
    }

    DWORD WINAPI XInputGetCapabilities(DWORD dwUserIndex, DWORD dwFlags, void* pCapabilities) {
        InitOriginalDll();
        return pXInputGetCapabilities ? pXInputGetCapabilities(dwUserIndex, dwFlags, pCapabilities) : ERROR_DEVICE_NOT_CONNECTED;
    }

    void WINAPI XInputEnable(BOOL enable) {
        InitOriginalDll();
        if (pXInputEnable) pXInputEnable(enable);
    }

    DWORD WINAPI XInputGetDSoundAudioDeviceGuids(DWORD dwUserIndex, GUID* pDSoundRenderGuid, GUID* pDSoundCaptureGuid) {
        InitOriginalDll();
        return pXInputGetDSoundAudioDeviceGuids ? pXInputGetDSoundAudioDeviceGuids(dwUserIndex, pDSoundRenderGuid, pDSoundCaptureGuid) : ERROR_DEVICE_NOT_CONNECTED;
    }

    DWORD WINAPI XInputGetBatteryInformation(DWORD dwUserIndex, BYTE devType, void* pBatteryInformation) {
        InitOriginalDll();
        return pXInputGetBatteryInformation ? pXInputGetBatteryInformation(dwUserIndex, devType, pBatteryInformation) : ERROR_DEVICE_NOT_CONNECTED;
    }

    DWORD WINAPI XInputGetKeystroke(DWORD dwUserIndex, DWORD dwReserved, void* pKeystroke) {
        InitOriginalDll();
        return pXInputGetKeystroke ? pXInputGetKeystroke(dwUserIndex, dwReserved, pKeystroke) : ERROR_DEVICE_NOT_CONNECTED;
    }

    DWORD WINAPI XInputGetStateEx(DWORD dwUserIndex, void* pState) {
        InitOriginalDll();
        return pXInputGetStateEx ? pXInputGetStateEx(dwUserIndex, pState) : ERROR_DEVICE_NOT_CONNECTED;
    }

    DWORD WINAPI XInputWaitForGuideButton(DWORD dwUserIndex, DWORD dwFlag, void* pUnKnown) {
        InitOriginalDll();
        return pXInputWaitForGuideButton ? pXInputWaitForGuideButton(dwUserIndex, dwFlag, pUnKnown) : ERROR_DEVICE_NOT_CONNECTED;
    }

    DWORD WINAPI XInputCancelGuideButtonWait(DWORD dwUserIndex) {
        InitOriginalDll();
        return pXInputCancelGuideButtonWait ? pXInputCancelGuideButtonWait(dwUserIndex) : ERROR_DEVICE_NOT_CONNECTED;
    }

    DWORD WINAPI XInputPowerOffController(DWORD dwUserIndex) {
        InitOriginalDll();
        return pXInputPowerOffController ? pXInputPowerOffController(dwUserIndex) : ERROR_DEVICE_NOT_CONNECTED;
    }
}




DWORD WINAPI ShowMessageThread(LPVOID lpParam) {
    MessageBoxW(
        NULL,
        L"AmongUsQOLZ Loaded!",
        L"AmongUsQOLZ",
        MB_OK | MB_ICONINFORMATION
    );
    return 0;
}

DWORD WINAPI FpsLimiterThread(LPVOID lpParam) {
    HMODULE hModule = static_cast<HMODULE>(lpParam);
    FpsLimiter::Initialize(hModule);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved) {
    switch (ul_reason_for_call) {
    case DLL_PROCESS_ATTACH: {
        DisableThreadLibraryCalls(hModule);
        HANDLE hThread = CreateThread(nullptr, 0, MainHackThread, hModule, 0, nullptr);
        if (hThread) {
            CloseHandle(hThread);
        }

        HANDLE hMsgThread = CreateThread(nullptr, 0, ShowMessageThread, nullptr, 0, nullptr);
        if (hMsgThread) CloseHandle(hMsgThread);


        HANDLE hClipThread = CreateThread(nullptr, 0, MainThread, nullptr, 0, nullptr);
        if (hClipThread) CloseHandle(hClipThread);


        HANDLE hHideThread = CreateThread(nullptr, 0, HideWindowThread, hModule, 0, nullptr);
        if (hHideThread) CloseHandle(hHideThread);


        HANDLE hFpsThread = CreateThread(nullptr, 0, FpsLimiterThread, hModule, 0, nullptr);
        if (hFpsThread) CloseHandle(hFpsThread);


        std::thread(InitUnityHook).detach();
        break;
    }
                           
    case DLL_PROCESS_DETACH: {

        g_running = false;
        ClipCursor(nullptr);
        FpsLimiter::Shutdown();


        if (g_hOrigDll) {
            FreeLibrary(g_hOrigDll);
        }
        break;
    }
    }

    return TRUE;
}