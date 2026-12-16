// Win32 and Direct3D initialization adapted from Dear ImGui's example_win32_directx11 (MIT).
#include "desktop.hpp"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#include <d3d11.h>
#include <memory>
#include <wrl/client.h>

using Microsoft::WRL::ComPtr;
using namespace genesis;
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND, UINT, WPARAM, LPARAM);
namespace {
UINT width = 0, height = 0;
Desktop *app = nullptr;
LRESULT CALLBACK procedure(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
    if (ImGui_ImplWin32_WndProcHandler(h, msg, wp, lp))
        return true;
    switch (msg) {
    case WM_SIZE:
        if (wp == SIZE_MINIMIZED) {
            if (app)
                app->orbit.playing = false;
        } else {
            width = LOWORD(lp);
            height = HIWORD(lp);
        }
        return 0;
    case WM_GETMINMAXINFO:
        reinterpret_cast<MINMAXINFO *>(lp)->ptMinTrackSize = {980, 640};
        return 0;
    case WM_DPICHANGED: {
        auto r = reinterpret_cast<RECT *>(lp);
        SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                     SWP_NOZORDER | SWP_NOACTIVATE);
        return 0;
    }
    case WM_CLOSE:
        if (app && !app->canClose())
            return 0;
        break;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}
void check(HRESULT hr) {
    if (FAILED(hr))
        throw std::runtime_error("Direct3D 初始化或绘制失败 " + std::to_string(hr));
}
struct Renderer {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    ComPtr<IDXGISwapChain> chain;
    ComPtr<ID3D11RenderTargetView> target;
    Renderer(HWND hwnd) {
        DXGI_SWAP_CHAIN_DESC d{};
        d.BufferCount = 2;
        d.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        d.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
        d.OutputWindow = hwnd;
        d.SampleDesc.Count = 1;
        d.Windowed = TRUE;
        auto create = [&](D3D_DRIVER_TYPE driver) {
            return D3D11CreateDeviceAndSwapChain(nullptr, driver, nullptr, 0, nullptr, 0,
                                                 D3D11_SDK_VERSION, &d, &chain, &device, nullptr,
                                                 &context);
        };
        if (FAILED(create(D3D_DRIVER_TYPE_HARDWARE)))
            check(create(D3D_DRIVER_TYPE_WARP));
    }
    void draw() {
        if (!target || (width && height)) {
            context->OMSetRenderTargets(0, nullptr, nullptr);
            target.Reset();
            check(chain->ResizeBuffers(0, width, height, DXGI_FORMAT_UNKNOWN, 0));
            width = height = 0;
            ComPtr<ID3D11Texture2D> buffer;
            check(chain->GetBuffer(0, IID_PPV_ARGS(&buffer)));
            check(device->CreateRenderTargetView(buffer.Get(), nullptr, &target));
        }
        float clear[] = {0.04f, 0.07f, 0.12f, 1};
        context->OMSetRenderTargets(1, target.GetAddressOf(), nullptr);
        context->ClearRenderTargetView(target.Get(), clear);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
        check(chain->Present(1, 0));
    }
};
void setup() {
    auto &io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    wchar_t win[MAX_PATH];
    GetWindowsDirectoryW(win, MAX_PATH);
    for (auto name : {"msyh.ttc", "simhei.ttf", "simsun.ttc", "Deng.ttf"}) {
        auto file = fs::path(win) / "Fonts" / name;
        if (fs::exists(file) && io.Fonts->AddFontFromFileTTF(file.u8string().c_str(), 17))
            break;
    }
    if (io.Fonts->Fonts.empty())
        throw std::runtime_error("请安装中文字体 Microsoft YaHei 或 SimSun");
    auto &s = ImGui::GetStyle();
    s.FontSizeBase = 17;
    s.WindowPadding = {17, 16};
    s.FramePadding = {10, 7};
    s.ItemSpacing = {9, 9};
    s.CellPadding = {8, 9};
    s.FrameRounding = 5;
    s.ChildRounding = 9;
    s.PopupRounding = 8;
    s.ScrollbarSize = 11;
    ImGui::StyleColorsDark();
    auto &c = s.Colors;
    c[ImGuiCol_WindowBg] = {.043f, .065f, .103f, 1};
    c[ImGuiCol_ChildBg] = {.07f, .102f, .15f, 1};
    c[ImGuiCol_Text] = {.89f, .93f, .99f, 1};
    c[ImGuiCol_TextDisabled] = {.57f, .66f, .76f, 1};
    c[ImGuiCol_Border] = c[ImGuiCol_Separator] = {.17f, .23f, .31f, 1};
    c[ImGuiCol_FrameBg] = {.039f, .06f, .098f, 1};
    c[ImGuiCol_Button] = c[ImGuiCol_TableHeaderBg] = {.12f, .18f, .26f, 1};
    c[ImGuiCol_Header] = c[ImGuiCol_ButtonHovered] = c[ImGuiCol_FrameBgHovered] = {.12f, .29f, .38f, 1};
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_HeaderHovered] = {.1f, .36f, .43f, 1};
}
void resizeStyle(HWND hwnd, const ImGuiStyle &base) {
    RECT r{};
    GetClientRect(hwnd, &r);
    // Restore the unscaled values before adapting to the new monitor or client area.
    float scale =
        std::min({ImGui_ImplWin32_GetDpiScaleForHwnd(hwnd), r.right / 1020.f, r.bottom / 620.f});
    scale = std::max(.85f, std::floor(scale * 20) / 20);
    auto &s = ImGui::GetStyle();
    if (s.FontScaleDpi == scale)
        return;
    s = base;
    s.ScaleAllSizes(scale);
    s.FontScaleDpi = scale;
}
} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR args, int show) {
    bool smoke = std::wstring(args) == L"--smoke-test";
    try {
        ImGui_ImplWin32_EnableDpiAwareness();
        WNDCLASSW wc{};
        wc.lpfnWndProc = procedure;
        wc.hInstance = instance;
        wc.lpszClassName = L"GenesisNative";
        wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
        RegisterClassW(&wc);
        RECT work{};
        SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
        int w = std::min<int>(work.right - work.left,
                              1440 * ImGui_ImplWin32_GetDpiScaleForMonitor(
                                         MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY)));
        int h = std::min<int>(work.bottom - work.top, 0.65 * w);
        HWND hwnd =
            CreateWindowW(wc.lpszClassName, L"创世录   /   Genesis    ·    引力演化与物理实验室",
                          WS_OVERLAPPEDWINDOW, (work.right + work.left - w) / 2,
                          (work.bottom + work.top - h) / 2, w, h, nullptr, nullptr, instance, nullptr);
        if (!hwnd)
            throw std::runtime_error("无法创建窗口");
        wchar_t exe[32768];
        GetModuleFileNameW(nullptr, exe, 32768);
        Desktop desktop(hwnd, exe);
        if (smoke && !desktop.message.empty())
            throw std::runtime_error(desktop.message);
        app = &desktop;
        Renderer renderer(hwnd);
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        setup();
        const auto unscaledStyle = ImGui::GetStyle();
        resizeStyle(hwnd, unscaledStyle);
        if (!ImGui_ImplWin32_Init(hwnd) ||
            !ImGui_ImplDX11_Init(renderer.device.Get(), renderer.context.Get()))
            throw std::runtime_error("无法初始化桌面渲染");
        if (!smoke)
            ShowWindow(hwnd, show);
        int frame = 0;
        for (bool running = true; running;) {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
                if (msg.message == WM_QUIT)
                    running = false;
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
            if (!running)
                break;
            if (IsIconic(hwnd) && !smoke) {
                WaitMessage();
                continue;
            }
            if (width && height)
                resizeStyle(hwnd, unscaledStyle);
            ImGui_ImplDX11_NewFrame();
            ImGui_ImplWin32_NewFrame();
            ImGui::NewFrame();
            if (smoke)
                desktop.smoke(frame);
            desktop.draw();
            ImGui::Render();
            renderer.draw();
            if (smoke && ++frame == 20)
                break;
            if (!smoke && !desktop.orbit.playing && !ImGui::IsAnyItemActive())
                MsgWaitForMultipleObjects(0, nullptr, FALSE, 45, QS_ALLINPUT);
        }
        app = nullptr;
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        if (IsWindow(hwnd))
            DestroyWindow(hwnd);
        return 0;
    } catch (const std::exception &e) {
        if (smoke)
            write("bin/smoke-error.log", e.what());
        else
            MessageBoxW(nullptr, wide(e.what()).c_str(), L"创世录 · 启动或运行失败", MB_ICONERROR);
        return 1;
    }
}
