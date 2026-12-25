#include "FpsLimiter.h"
#include <d3d11.h>
#include <dxgi.h>
#include <fstream>
#include <string>
#include <chrono>
#include <thread>
#include <atomic>
#include "MinHook.h"
#pragma comment(lib, "libMinHook.x64.lib")
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

namespace FpsLimiter {

    typedef HRESULT(__stdcall* PresentFn)(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
    PresentFn oPresent = nullptr;

    WNDPROC oWndProc = nullptr;
    HWND g_GameWindow = nullptr;

    HMODULE g_hModule = nullptr;
    HANDLE g_WorkerThread = nullptr;

    std::atomic<bool> g_Running{ false };
    std::atomic<int> g_TargetFps{ 60 };
    std::atomic<bool> g_IsLimitEnabled{ false };
    std::atomic<bool> g_PlayBeep{ false };


    std::atomic<bool> g_EscPressed{ false };
    std::atomic<bool> g_FPressed{ false };
    bool g_ComboTriggered = false;

    auto g_LastFrameTime = std::chrono::high_resolution_clock::now();


    LRESULT CALLBACK hkWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
        if (uMsg == WM_KEYDOWN || uMsg == WM_SYSKEYDOWN) {
            if (wParam == VK_ESCAPE) g_EscPressed.store(true, std::memory_order_relaxed);
            if (wParam == 'F') g_FPressed.store(true, std::memory_order_relaxed);


            if (g_EscPressed.load(std::memory_order_relaxed) && g_FPressed.load(std::memory_order_relaxed)) {
                if (!g_ComboTriggered) {
                    g_ComboTriggered = true;
                    bool newState = !g_IsLimitEnabled.load(std::memory_order_relaxed);
                    g_IsLimitEnabled.store(newState, std::memory_order_relaxed);
                    g_PlayBeep.store(true, std::memory_order_release);
                }
            }
        }
        else if (uMsg == WM_KEYUP || uMsg == WM_SYSKEYUP) {
            if (wParam == VK_ESCAPE) {
                g_EscPressed.store(false, std::memory_order_relaxed);
                g_ComboTriggered = false;
            }
            if (wParam == 'F') {
                g_FPressed.store(false, std::memory_order_relaxed);
                g_ComboTriggered = false;
            }
        }
        else if (uMsg == WM_KILLFOCUS) {

            g_EscPressed.store(false, std::memory_order_relaxed);
            g_FPressed.store(false, std::memory_order_relaxed);
            g_ComboTriggered = false;
        }

        return CallWindowProcA(oWndProc, hWnd, uMsg, wParam, lParam);
    }


    void UpdateFpsFromConfig() {
        char dllPath[MAX_PATH];
        if (GetModuleFileNameA(g_hModule, dllPath, MAX_PATH) == 0) return;

        std::string path(dllPath);
        size_t lastSlash = path.find_last_of("\\/");
        if (lastSlash != std::string::npos) {
            path = path.substr(0, lastSlash + 1) + "fps_limit.txt";
        }

        std::ifstream file(path);
        if (file.is_open()) {
            int parsedFps = 0;
            if (file >> parsedFps && parsedFps > 0) {
                g_TargetFps.store(parsedFps, std::memory_order_relaxed);
            }
            file.close();
        }
    }


    DWORD WINAPI WorkerThread(LPVOID lpParam) {
        auto lastConfigCheck = std::chrono::high_resolution_clock::now();
        UpdateFpsFromConfig();

        while (g_Running.load(std::memory_order_acquire)) {

            if (g_PlayBeep.exchange(false, std::memory_order_acq_rel)) {
                bool state = g_IsLimitEnabled.load(std::memory_order_relaxed);
                Beep(state ? 800 : 400, 120);
            }


            auto now = std::chrono::high_resolution_clock::now();
            if (std::chrono::duration<double>(now - lastConfigCheck).count() >= 1.0) {
                UpdateFpsFromConfig();
                lastConfigCheck = now;
            }

            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }

        return 0;
    }


    HRESULT __stdcall hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags) {

        if (g_GameWindow == nullptr) {
            DXGI_SWAP_CHAIN_DESC desc;
            if (SUCCEEDED(pSwapChain->GetDesc(&desc))) {
                g_GameWindow = desc.OutputWindow;
                if (g_GameWindow != nullptr) {
                    oWndProc = reinterpret_cast<WNDPROC>(
                        SetWindowLongPtrA(g_GameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(hkWndProc))
                        );
                }
            }
        }

        bool enabled = g_IsLimitEnabled.load(std::memory_order_relaxed);
        int targetFps = g_TargetFps.load(std::memory_order_relaxed);

        if (enabled && targetFps > 0) {
            auto now = std::chrono::high_resolution_clock::now();
            double targetFrameTime = 1.0 / static_cast<double>(targetFps);
            double elapsed = std::chrono::duration<double>(now - g_LastFrameTime).count();

            if (elapsed < targetFrameTime) {
                double remaining = targetFrameTime - elapsed;

                if (remaining > 0.002) {
                    std::this_thread::sleep_for(std::chrono::milliseconds(static_cast<int>((remaining - 0.0015) * 1000)));
                }

                while (std::chrono::duration<double>(std::chrono::high_resolution_clock::now() - g_LastFrameTime).count() < targetFrameTime) {
                    YieldProcessor();
                }
            }
        }

        g_LastFrameTime = std::chrono::high_resolution_clock::now();

        return oPresent(pSwapChain, SyncInterval, Flags);
    }


    void* GetPresentAddress() {
        WNDCLASSEXA wc = { sizeof(WNDCLASSEXA), CS_CLASSDC, DefWindowProcA, 0L, 0L, GetModuleHandleA(nullptr), nullptr, nullptr, nullptr, nullptr, "DummyDX11", nullptr };
        RegisterClassExA(&wc);
        HWND hWnd = CreateWindowA("DummyDX11", nullptr, WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, wc.hInstance, nullptr);

        DXGI_SWAP_CHAIN_DESC sd{};
        sd.BufferCount = 1;
        sd.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        sd.OutputWindow = hWnd;
        sd.SampleDesc.Count = 1;
        sd.Windowed = TRUE;
        sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

        IDXGISwapChain* pSwapChain = nullptr;
        ID3D11Device* pDevice = nullptr;
        ID3D11DeviceContext* pContext = nullptr;
        D3D_FEATURE_LEVEL featureLevel;

        void* pPresentAddr = nullptr;

        if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, nullptr, 0, D3D11_SDK_VERSION, &sd, &pSwapChain, &pDevice, &featureLevel, &pContext))) {
            void** vTable = *reinterpret_cast<void***>(pSwapChain);
            pPresentAddr = vTable[8];

            pSwapChain->Release();
            pDevice->Release();
            pContext->Release();
        }

        DestroyWindow(hWnd);
        UnregisterClassA("DummyDX11", wc.hInstance);

        return pPresentAddr;
    }

    void Initialize(HMODULE hModule) {
        g_hModule = hModule;
        g_Running.store(true, std::memory_order_release);

        g_WorkerThread = CreateThread(nullptr, 0, WorkerThread, nullptr, 0, nullptr);

        while (GetModuleHandleA("d3d11.dll") == nullptr) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }

        void* pPresent = GetPresentAddress();
        if (pPresent != nullptr) {
            if (MH_Initialize() == MH_OK) {
                MH_CreateHook(pPresent, &hkPresent, reinterpret_cast<void**>(&oPresent));
                MH_EnableHook(pPresent);
            }
        }
    }

    void Shutdown() {

        if (g_GameWindow != nullptr && oWndProc != nullptr) {
            SetWindowLongPtrA(g_GameWindow, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(oWndProc));
        }

        g_Running.store(false, std::memory_order_release);
        if (g_WorkerThread != nullptr) {
            WaitForSingleObject(g_WorkerThread, 1000);
            CloseHandle(g_WorkerThread);
            g_WorkerThread = nullptr;
        }

        MH_DisableHook(MH_ALL_HOOKS);
        MH_Uninitialize();
    }
}