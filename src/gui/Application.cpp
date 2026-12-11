#include "Application.hpp"

#include <cstdint>
#include <d3d11.h>
#include <dwmapi.h>

#include <windows.h>

#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include "resources/resource.h"

// Forward-declared by the Win32 backend.
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd,
                                                             UINT msg,
                                                             WPARAM wParam,
                                                             LPARAM lParam);

namespace lotus::gui {
namespace {

// Device/swap-chain state. File-scope to match the proven ImGui sample WndProc.
ID3D11Device* g_device = nullptr;
ID3D11DeviceContext* g_context = nullptr;
IDXGISwapChain* g_swapChain = nullptr;
ID3D11RenderTargetView* g_rtv = nullptr;
HWND g_hwnd = nullptr;
bool g_quit = false;
UINT g_resizeWidth = 0;
UINT g_resizeHeight = 0;

void createRenderTarget() {
    ID3D11Texture2D* backBuffer = nullptr;
    g_swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (backBuffer) {
        g_device->CreateRenderTargetView(backBuffer, nullptr, &g_rtv);
        backBuffer->Release();
    }
}

void cleanupRenderTarget() {
    if (g_rtv) {
        g_rtv->Release();
        g_rtv = nullptr;
    }
}

bool createDevice(HWND hwnd) {
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount = 2;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferDesc.RefreshRate.Numerator = 60;
    desc.BufferDesc.RefreshRate.Denominator = 1;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow = hwnd;
    desc.SampleDesc.Count = 1;
    desc.Windowed = TRUE;
    desc.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_0};
    D3D_FEATURE_LEVEL obtained{};
    const HRESULT hr = D3D11CreateDeviceAndSwapChain(nullptr,
                                                     D3D_DRIVER_TYPE_HARDWARE,
                                                     nullptr,
                                                     0,
                                                     levels,
                                                     2,
                                                     D3D11_SDK_VERSION,
                                                     &desc,
                                                     &g_swapChain,
                                                     &g_device,
                                                     &obtained,
                                                     &g_context);
    if (FAILED(hr)) {
        return false;
    }
    createRenderTarget();
    return true;
}

void cleanupDevice() {
    cleanupRenderTarget();
    if (g_swapChain) {
        g_swapChain->Release();
        g_swapChain = nullptr;
    }
    if (g_context) {
        g_context->Release();
        g_context = nullptr;
    }
    if (g_device) {
        g_device->Release();
        g_device = nullptr;
    }
}

LRESULT WINAPI wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam)) {
        return true;
    }
    switch (msg) {
        case WM_SIZE:
            if (wParam != SIZE_MINIMIZED) {
                g_resizeWidth = LOWORD(lParam);
                g_resizeHeight = HIWORD(lParam);
            }
            return 0;
        case WM_SYSCOMMAND:
            if ((wParam & 0xFFF0) == SC_KEYMENU) { // disable ALT application menu
                return 0;
            }
            break;
        case WM_DESTROY:
            ::PostQuitMessage(0);
            return 0;
    }
    return ::DefWindowProcW(hwnd, msg, wParam, lParam);
}

void enableDarkTitleBar(HWND hwnd) {
    BOOL dark = TRUE;
    // DWMWA_USE_IMMERSIVE_DARK_MODE == 20 on current Windows 10/11.
    ::DwmSetWindowAttribute(hwnd, 20, &dark, sizeof(dark));
}

} // namespace

Application::~Application() {
    shutdown();
}

bool Application::initialize(const wchar_t* title, int width, int height) {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_CLASSDC;
    wc.lpfnWndProc = wndProc;
    wc.hInstance = ::GetModuleHandleW(nullptr);
    wc.hCursor = ::LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = ::LoadIconW(wc.hInstance, MAKEINTRESOURCEW(IDI_LOTUS));
    wc.hIconSm = wc.hIcon;
    wc.lpszClassName = L"LotusInjectorWindow";
    ::RegisterClassExW(&wc);

    g_hwnd = ::CreateWindowW(wc.lpszClassName,
                             title,
                             WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT,
                             CW_USEDEFAULT,
                             width,
                             height,
                             nullptr,
                             nullptr,
                             wc.hInstance,
                             nullptr);
    if (!g_hwnd) {
        ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
        return false;
    }

    if (!createDevice(g_hwnd)) {
        cleanupDevice();
        ::DestroyWindow(g_hwnd);
        ::UnregisterClassW(wc.lpszClassName, wc.hInstance);
        g_hwnd = nullptr;
        return false;
    }

    enableDarkTitleBar(g_hwnd);
    ::ShowWindow(g_hwnd, SW_SHOWDEFAULT);
    ::UpdateWindow(g_hwnd);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
    io.IniFilename = nullptr; // we persist our own config, not imgui.ini

    ImGui_ImplWin32_Init(g_hwnd);
    ImGui_ImplDX11_Init(g_device, g_context);

    initialized_ = true;
    g_quit = false;
    return true;
}

void Application::run(const std::function<void()>& onFrame) {
    const ImVec4 clear(0.06f, 0.07f, 0.08f, 1.0f);

    while (!g_quit) {
        MSG msg;
        while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
            if (msg.message == WM_QUIT) {
                g_quit = true;
            }
        }
        if (g_quit) {
            break;
        }

        // Handle a pending resize.
        if (g_resizeWidth != 0 && g_resizeHeight != 0) {
            cleanupRenderTarget();
            g_swapChain->ResizeBuffers(0, g_resizeWidth, g_resizeHeight, DXGI_FORMAT_UNKNOWN, 0);
            g_resizeWidth = g_resizeHeight = 0;
            createRenderTarget();
        }

        // If minimised, idle gently instead of spinning.
        if (::IsIconic(g_hwnd)) {
            ::Sleep(16);
            continue;
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();

        onFrame();

        ImGui::Render();
        g_context->OMSetRenderTargets(1, &g_rtv, nullptr);
        const float rgba[4] = {clear.x, clear.y, clear.z, clear.w};
        g_context->ClearRenderTargetView(g_rtv, rgba);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        g_swapChain->Present(1, 0); // vsync — keeps CPU/GPU use low
    }
}

void Application::requestClose() {
    g_quit = true;
}

void* Application::nativeHandle() const {
    return g_hwnd;
}

void Application::shutdown() {
    if (!initialized_) {
        return;
    }
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
    cleanupDevice();
    if (g_hwnd) {
        ::DestroyWindow(g_hwnd);
        ::UnregisterClassW(L"LotusInjectorWindow", ::GetModuleHandleW(nullptr));
        g_hwnd = nullptr;
    }
    initialized_ = false;
}

} // namespace lotus::gui
