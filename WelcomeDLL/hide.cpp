#include "hider.h"
#include <TlHelp32.h>


HWND FindUnityWindow() {
    HWND hwnd = nullptr;
    DWORD currentProcessId = GetCurrentProcessId();

    while ((hwnd = FindWindowExA(nullptr, hwnd, "UnityWndClass", nullptr)) != nullptr) {
        DWORD windowProcessId = 0;
        GetWindowThreadProcessId(hwnd, &windowProcessId);
        if (windowProcessId == currentProcessId) {
            return hwnd;
        }
    }
    return nullptr;
}


void ToggleGameThreads(bool suspend) {
    DWORD currentProcessId = GetCurrentProcessId();
    DWORD currentThreadId = GetCurrentThreadId();


    HANDLE hSnapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (hSnapshot == INVALID_HANDLE_VALUE) {
        return;
    }

    THREADENTRY32 te;
    te.dwSize = sizeof(THREADENTRY32);

    if (Thread32First(hSnapshot, &te)) {
        do {

            if (te.th32OwnerProcessID == currentProcessId && te.th32ThreadID != currentThreadId) {
                HANDLE hThread = OpenThread(THREAD_SUSPEND_RESUME, FALSE, te.th32ThreadID);
                if (hThread != nullptr) {
                    if (suspend) {
                        SuspendThread(hThread);
                    }
                    else {
                        ResumeThread(hThread);
                    }
                    CloseHandle(hThread);
                }
            }
        } while (Thread32Next(hSnapshot, &te));
    }

    CloseHandle(hSnapshot);
}

DWORD WINAPI HideWindowThread(LPVOID lpParam) {
    bool isHidden = false;
    bool wasPressed = false;

    while (true) {
        bool isEscDown = (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
        bool isMDown = (GetAsyncKeyState(0x4D) & 0x8000) != 0;
        bool isComboPressed = isEscDown && isMDown;

        if (isComboPressed && !wasPressed) {
            HWND unityHwnd = FindUnityWindow();
            if (unityHwnd != nullptr) {
                isHidden = !isHidden;

                if (isHidden) {

                    ShowWindow(unityHwnd, SW_HIDE);

                    ToggleGameThreads(true);
                }
                else {

                    ToggleGameThreads(false);

                    ShowWindow(unityHwnd, SW_SHOW);
                }
            }
        }

        wasPressed = isComboPressed;
        Sleep(50);
    }

    return 0;
}