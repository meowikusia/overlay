#include "renderer.hpp"
#include <Windows.h>
#include <cstdio>

static DWORD WINAPI main_thread(LPVOID param)
{
    const auto self = static_cast<HMODULE>(param);

    renderer::init(self);

    while (true)
    {
        
        if (GetAsyncKeyState(VK_END) & 1)
            break;

        Sleep(100);
    }

    renderer::shutdown();
    FreeLibraryAndExitThread(self, 0);
    return 0;
}

BOOL APIENTRY DllMain(HMODULE hModule, DWORD reason, LPVOID )
{
    if (reason == DLL_PROCESS_ATTACH)
    {
        DisableThreadLibraryCalls(hModule);

        HANDLE thread = CreateThread(
            nullptr, 0,
            main_thread,
            hModule,
            0, nullptr
        );

        if (thread)
            CloseHandle(thread);
    }

    return TRUE;
}
