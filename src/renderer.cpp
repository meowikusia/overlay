#include "renderer.hpp"
#include "hooks.hpp"

#include <mutex>
#include <cstdio>
#include <TlHelp32.h>
#include <Psapi.h>
#pragma comment(lib, "psapi.lib")

static void apply_custom_style();
static void hook_discord_overlay(std::uintptr_t base);
static void hook_d3d11_direct();

static std::once_flag           g_init_flag;
static bool                     g_show_overlay       = false;
static bool                     g_window_focused     = true;
static bool                     g_running            = true;

static HMODULE                  g_self_module        = nullptr;
static HWND                     g_target_hwnd        = nullptr;
static HWND                     g_hook_hwnd          = nullptr;

static int                      g_screen_w           = 0;
static int                      g_screen_h           = 0;
static RECT                     g_window_rect        = {};
static RECT                     g_client_rect        = {};

static WNDPROC                  g_original_wndproc   = nullptr;

static present_fn               g_original_present       = nullptr;
static resize_fn                g_original_resize        = nullptr;

static DXGI_SWAP_CHAIN_DESC     g_swap_desc          = {};
static ID3D11Device*            g_device             = nullptr;
static ID3D11DeviceContext*     g_context            = nullptr;
static ID3D11RenderTargetView*  g_render_target      = nullptr;
static ID3D11Texture2D*         g_back_buffer        = nullptr;
static IDXGISwapChain*          g_swap_chain         = nullptr;

static LRESULT CALLBACK hk_wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wp, lp))
        return TRUE;

    ImGui::GetIO().MouseDrawCursor = g_show_overlay;

    switch (msg)
    {
    case WM_KILLFOCUS:
        g_window_focused = false;
        break;

    case WM_SETFOCUS:
        g_window_focused = true;
        break;

    case WM_KEYDOWN:
        if (wp == VK_INSERT)
            g_show_overlay = !g_show_overlay;
        break;

    case WM_MOUSEMOVE:
    case WM_LBUTTONDOWN: case WM_LBUTTONUP:
    case WM_RBUTTONDOWN: case WM_RBUTTONUP:
    case WM_MBUTTONDOWN: case WM_MBUTTONUP:
    case WM_MOUSEWHEEL:
    case WM_CHAR:
    case WM_KEYUP:
    case WM_SYSKEYDOWN: case WM_SYSKEYUP:
    case WM_XBUTTONDOWN: case WM_XBUTTONUP:
        if (g_show_overlay)
            return TRUE;
        break;
    }

    return CallWindowProcW(g_original_wndproc, hwnd, msg, wp, lp);
}

static HRESULT STDMETHODCALLTYPE hk_present(IDXGISwapChain* swap_chain, UINT sync, UINT flags)
{
    
    std::call_once(g_init_flag, [&]()
    {
        swap_chain->GetDesc(&g_swap_desc);
        swap_chain->GetDevice(__uuidof(ID3D11Device), reinterpret_cast<void**>(&g_device));
        swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&g_back_buffer));

        HWND wnd = g_swap_desc.OutputWindow;
        g_original_wndproc = reinterpret_cast<WNDPROC>(
            SetWindowLongPtrW(wnd, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(hk_wnd_proc))
        );

        g_device->GetImmediateContext(&g_context);
        g_device->CreateRenderTargetView(g_back_buffer, nullptr, &g_render_target);
        g_back_buffer->Release();

        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.ConfigFlags = ImGuiConfigFlags_NoMouseCursorChange;
        io.IniFilename = nullptr;   

        ImGui::StyleColorsDark();
        apply_custom_style();

        ImGui_ImplWin32_Init(wnd);
        ImGui_ImplDX11_Init(g_device, g_context);

        std::printf("ImGui initalised\n");
    });

    if (!g_render_target)
    {
        swap_chain->GetBuffer(0, __uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&g_back_buffer));
        g_device->CreateRenderTargetView(g_back_buffer, nullptr, &g_render_target);
        g_back_buffer->Release();
    }

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    if (g_show_overlay)
    {
        
        ImDrawList* bg = ImGui::GetBackgroundDrawList();
        bg->AddRectFilled(
            ImVec2(0, 0),
            ImVec2(static_cast<float>(g_screen_w), static_cast<float>(g_screen_h)),
            ImColor(0.0f, 0.0f, 0.0f, 0.45f)
        );

        ImGui::SetNextWindowSize(ImVec2(420, 280), ImGuiCond_Once);
        ImGui::SetNextWindowPos(
            ImVec2(g_screen_w * 0.5f, g_screen_h * 0.5f),
            ImGuiCond_Once,
            ImVec2(0.5f, 0.5f)
        );

        if (ImGui::Begin("Discord Overlay", &g_show_overlay, ImGuiWindowFlags_NoCollapse))
        {
            ImGui::Text("Screen: %d x %d", g_screen_w, g_screen_h);
            ImGui::Text("FPS: %.1f", ImGui::GetIO().Framerate);
        }
        ImGui::End();
    }

    ImGui::Render();
    g_context->OMSetRenderTargets(1, &g_render_target, nullptr);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    return g_original_present(swap_chain, sync, flags);
}

static HRESULT STDMETHODCALLTYPE hk_resize_buffers(
    IDXGISwapChain* swap_chain,
    UINT buffer_count, UINT width, UINT height,
    DXGI_FORMAT format, UINT flags)
{
    if (g_render_target)
    {
        g_render_target->Release();
        g_render_target = nullptr;
    }

    GetWindowRect(g_swap_desc.OutputWindow, &g_window_rect);
    GetClientRect(g_swap_desc.OutputWindow, &g_client_rect);
    g_screen_w = g_client_rect.right  - g_client_rect.left;
    g_screen_h = g_client_rect.bottom - g_client_rect.top;

    return g_original_resize(swap_chain, buffer_count, width, height, format, flags);
}

static void apply_custom_style()
{
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding    = 6.0f;
    style.FrameRounding     = 4.0f;
    style.GrabRounding      = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.WindowPadding     = ImVec2(10, 10);
    style.FramePadding      = ImVec2(6, 4);
    style.ItemSpacing       = ImVec2(8, 6);
    style.WindowBorderSize  = 1.0f;
    style.FrameBorderSize   = 0.0f;

    ImVec4 accent     = ImVec4(0.26f, 0.59f, 0.98f, 1.00f);
    ImVec4 accent_dim = ImVec4(0.20f, 0.45f, 0.80f, 1.00f);

    auto& c = style.Colors;
    c[ImGuiCol_WindowBg]        = ImVec4(0.08f, 0.08f, 0.10f, 0.94f);
    c[ImGuiCol_TitleBg]         = ImVec4(0.06f, 0.06f, 0.08f, 1.00f);
    c[ImGuiCol_TitleBgActive]   = accent_dim;
    c[ImGuiCol_FrameBg]         = ImVec4(0.14f, 0.14f, 0.17f, 1.00f);
    c[ImGuiCol_FrameBgHovered]  = ImVec4(0.22f, 0.22f, 0.26f, 1.00f);
    c[ImGuiCol_FrameBgActive]   = ImVec4(0.30f, 0.30f, 0.35f, 1.00f);
    c[ImGuiCol_Button]          = accent_dim;
    c[ImGuiCol_ButtonHovered]   = accent;
    c[ImGuiCol_ButtonActive]    = ImVec4(0.15f, 0.35f, 0.65f, 1.00f);
    c[ImGuiCol_SliderGrab]      = accent;
    c[ImGuiCol_SliderGrabActive]= ImVec4(0.30f, 0.65f, 1.00f, 1.00f);
    c[ImGuiCol_CheckMark]       = accent;
    c[ImGuiCol_Header]          = accent_dim;
    c[ImGuiCol_HeaderHovered]   = accent;
    c[ImGuiCol_Separator]       = ImVec4(0.28f, 0.28f, 0.30f, 1.00f);
}

void renderer::init(HMODULE self_module)
{
    g_self_module = self_module;

    AllocConsole();
    FILE* f = nullptr;
    freopen_s(&f, "CONOUT$", "w", stdout);

    std::printf("Initialising...\n");

    g_target_hwnd = GetForegroundWindow();
    g_hook_hwnd   = reinterpret_cast<HWND>(CreateMenu());

    GetWindowRect(g_target_hwnd, &g_window_rect);
    GetClientRect(g_target_hwnd, &g_client_rect);
    g_screen_w = g_client_rect.right  - g_client_rect.left;
    g_screen_h = g_client_rect.bottom - g_client_rect.top;

    std::uintptr_t discord_base = 0;
    const char* found_name = nullptr;

    const char* discord_names[] = {
        "DiscordHook64.dll",
        "DiscordHook.dll",
        "discord_overlay_sdk_x64.dll",
        "discord_overlay_sdk_x86.dll",
    };

    for (auto name : discord_names)
    {
        HMODULE hmod = GetModuleHandleA(name);
        if (hmod)
        {
            discord_base = reinterpret_cast<std::uintptr_t>(hmod);
            found_name = name;
            std::printf("GetModuleHandle: %s @ 0x%llX\n", name, discord_base);
            break;
        }
    }

    if (!discord_base)
    {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, GetCurrentProcessId());
        if (snap != INVALID_HANDLE_VALUE)
        {
            MODULEENTRY32W me{};
            me.dwSize = sizeof(me);
            if (Module32FirstW(snap, &me))
            {
                do
                {
                    char narrow[MAX_PATH]{};
                    WideCharToMultiByte(CP_ACP, 0, me.szModule, -1, narrow, MAX_PATH, nullptr, nullptr);

                    for (auto name : discord_names)
                    {
                        if (_stricmp(narrow, name) == 0)
                        {
                            discord_base = reinterpret_cast<std::uintptr_t>(me.modBaseAddr);
                            found_name = name;
                            std::printf("Found via Toolhelp: %s @ 0x%llX (size: 0x%X)\n",
                                name, discord_base, me.modBaseSize);
                            break;
                        }
                    }
                    if (discord_base) break;
                } while (Module32NextW(snap, &me));
            }
            CloseHandle(snap);
        }
    }

    if (!discord_base)
    {
        HMODULE modules[1024]{};
        DWORD needed = 0;
        if (EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &needed))
        {
            for (DWORD i = 0; i < (needed / sizeof(HMODULE)); i++)
            {
                char mod_name[MAX_PATH]{};
                if (GetModuleBaseNameA(GetCurrentProcess(), modules[i], mod_name, MAX_PATH))
                {
                    for (auto name : discord_names)
                    {
                        if (_stricmp(mod_name, name) == 0)
                        {
                            discord_base = reinterpret_cast<std::uintptr_t>(modules[i]);
                            found_name = name;
                            std::printf("Found via EnumProcessModules: %s @ 0x%llX\n",
                                name, discord_base);
                            break;
                        }
                    }
                    if (discord_base) break;
                }
            }
        }
    }

    if (discord_base)
    {
        hook_discord_overlay(discord_base);
        return;
    }

    std::printf("Discord overlay not found, hooking D3D11 directly\n");
    hook_d3d11_direct();
}

static void hook_discord_overlay(std::uintptr_t base)
{
    const auto present_addr = base + discord_overlay::present_offset;
    const auto resize_addr  = base + discord_overlay::resize_buffers_offset;

    std::printf(
        "Discord module: 0x%llX\n"
        "Present address: 0x%llX\n"
        "ResizeBuffers address: 0x%llX\n",
        base, present_addr, resize_addr
    );

    g_original_present = reinterpret_cast<present_fn>(
        vmt::hook_address(present_addr, reinterpret_cast<void*>(&hk_present))
    );
    g_original_resize = reinterpret_cast<resize_fn>(
        vmt::hook_address(resize_addr, reinterpret_cast<void*>(&hk_resize_buffers))
    );

    std::printf("Successfully hijacked Discord overlay\n");
}

static void hook_d3d11_direct()
{
    
    D3D_FEATURE_LEVEL levels[] = { D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1 };
    D3D_FEATURE_LEVEL obtained{};

    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount                        = 1;
    desc.BufferDesc.Format                  = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferDesc.Scaling                 = DXGI_MODE_SCALING_UNSPECIFIED;
    desc.BufferDesc.ScanlineOrdering        = DXGI_MODE_SCANLINE_ORDER_UNSPECIFIED;
    desc.BufferUsage                        = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.Flags                              = DXGI_SWAP_CHAIN_FLAG_ALLOW_MODE_SWITCH;
    desc.OutputWindow                       = g_target_hwnd;
    desc.SampleDesc.Count                   = 1;
    desc.Windowed                           = TRUE;
    desc.SwapEffect                         = DXGI_SWAP_EFFECT_DISCARD;
    desc.BufferDesc.Width                   = 1;
    desc.BufferDesc.Height                  = 1;
    desc.BufferDesc.RefreshRate.Numerator   = 0;
    desc.BufferDesc.RefreshRate.Denominator = 1;

    IDXGISwapChain*     tmp_swap    = nullptr;
    ID3D11Device*       tmp_device  = nullptr;
    ID3D11DeviceContext* tmp_ctx    = nullptr;

    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, 0,
        levels, _countof(levels),
        D3D11_SDK_VERSION,
        &desc, &tmp_swap, &tmp_device, &obtained, &tmp_ctx
    );

    if (FAILED(hr))
    {
        std::printf("D3D11CreateDeviceAndSwapChain failed: 0x%lX\n", hr);
        return;
    }

    g_original_present = reinterpret_cast<present_fn>(
        vmt::hook(tmp_swap, d3d11_vtable::present, reinterpret_cast<void*>(&hk_present))
    );
    g_original_resize = reinterpret_cast<resize_fn>(
        vmt::hook(tmp_swap, d3d11_vtable::resize_buffers, reinterpret_cast<void*>(&hk_resize_buffers))
    );

    g_swap_chain = tmp_swap;
    g_device     = tmp_device;
    g_context    = tmp_ctx;

    std::printf("D3D11 hooked via vtable\n");
}

void renderer::shutdown()
{
    g_running = false;

    if (g_original_wndproc && g_swap_desc.OutputWindow)
    {
        SetWindowLongPtrW(
            g_swap_desc.OutputWindow, GWLP_WNDPROC,
            reinterpret_cast<LONG_PTR>(g_original_wndproc)
        );
    }

    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();

    if (g_render_target) { g_render_target->Release(); g_render_target = nullptr; }

    FreeConsole();
    std::printf("Shutting down...\n");
}

int renderer::get_width()
{
    return g_client_rect.right - g_client_rect.left;
}

int renderer::get_height()
{
    return g_client_rect.bottom - g_client_rect.top;
}

RECT renderer::get_client_rect()
{
    return g_client_rect;
}
