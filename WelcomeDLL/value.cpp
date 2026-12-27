#include "value.h"
#include <cstdint>
#include <vector>


uintptr_t ResolvePointerChain(uintptr_t basePtr, const std::vector<uintptr_t>& offsets) {
    uintptr_t addr = basePtr;

    for (size_t i = 0; i < offsets.size(); ++i) {

        if (addr == 0 || IsBadReadPtr(reinterpret_cast<void*>(addr), sizeof(uintptr_t))) {
            return 0;
        }

        addr = *reinterpret_cast<uintptr_t*>(addr);
        if (addr == 0) {
            return 0;
        }
        addr += offsets[i];
    }

    return addr;
}

DWORD WINAPI MainHackThread(LPVOID lpParam) {

    uintptr_t moduleBase = 0;
    while (moduleBase == 0) {
        moduleBase = reinterpret_cast<uintptr_t>(GetModuleHandleA("GameAssembly.dll"));
        Sleep(100);
    }


    uintptr_t basePointer = moduleBase + 0x02FD14F8;
    std::vector<uintptr_t> offsets = { 0x50, 0xB8, 0x10, 0x4C };

    while (true) {

        if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) && (GetAsyncKeyState('G') & 0x8000)) {


            uintptr_t finalAddress = ResolvePointerChain(basePointer, offsets);


            if (finalAddress != 0 && !IsBadWritePtr(reinterpret_cast<void*>(finalAddress), sizeof(int))) {


                *reinterpret_cast<int*>(finalAddress) = 999999999;


            }

            Sleep(300);
        }

        Sleep(10);
    }

    return 0;
}