#pragma once

#include <Windows.h>
#include <cstdint>
#include <string>

#include <d3d11.h>
#include <dxgi.h>
#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")

#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include "imgui_internal.h"

using present_fn      = HRESULT(__stdcall*)(IDXGISwapChain*, UINT, UINT);
using resize_fn       = HRESULT(__stdcall*)(IDXGISwapChain*, UINT, UINT, UINT, DXGI_FORMAT, UINT);

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace d3d11_vtable
{
    constexpr std::uint32_t present         = 8;
    constexpr std::uint32_t resize_buffers  = 13;
}

namespace discord_overlay
{
    
    constexpr std::uintptr_t present_offset        = 0x1280D0;
    constexpr std::uintptr_t resize_buffers_offset = 0x1280F8;
}

namespace renderer
{
    
    void init(HMODULE self_module);

    void shutdown();

    int  get_width();
    int  get_height();
    RECT get_client_rect();
}
