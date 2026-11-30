#include "d3d9_probe.hpp"

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>

#define NOMINMAX
#include <Windows.h>
#include <d3d9.h>

namespace
{
constexpr std::uint32_t kProbeSize = 64;
constexpr wchar_t kWindowClass[] = L"FNV64D3D9ProbeWindow";

LRESULT CALLBACK probe_window_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    return DefWindowProcW(window, message, wparam, lparam);
}

// A tiny owning pointer so every early return unwinds the D3D9 objects in reverse creation order.
template <typename T>
class ComPtr
{
public:
    ComPtr() = default;
    ~ComPtr() { reset(); }
    ComPtr(const ComPtr&) = delete;
    ComPtr& operator=(const ComPtr&) = delete;

    T* get() const noexcept { return pointer_; }
    T* operator->() const noexcept { return pointer_; }

    T** put() noexcept
    {
        reset();
        return &pointer_;
    }

    void adopt(T* pointer) noexcept
    {
        reset();
        pointer_ = pointer;
    }

    void reset() noexcept
    {
        if (pointer_ != nullptr)
        {
            pointer_->Release();
            pointer_ = nullptr;
        }
    }

private:
    T* pointer_ = nullptr;
};

std::string step_failed(const char* step, HRESULT result)
{
    char text[128];
    std::snprintf(text, sizeof(text), "%s failed (hr=0x%08lx)", step, static_cast<unsigned long>(result));
    return text;
}

// Registers the window class and creates the window, undoing both on destruction. The window is never shown.
struct ProbeWindow
{
    ProbeWindow() = default;
    ProbeWindow(const ProbeWindow&) = delete;
    ProbeWindow& operator=(const ProbeWindow&) = delete;

    ~ProbeWindow()
    {
        if (handle != nullptr)
            DestroyWindow(handle);
        // Only unregister a class this instance actually registered; an already-existing class belongs to someone else.
        if (class_atom != 0)
            UnregisterClassW(kWindowClass, instance);
    }

    bool create(std::string& error)
    {
        instance = GetModuleHandleW(nullptr);
        if (instance == nullptr)
        {
            const DWORD code = GetLastError();
            error = "GetModuleHandleW failed (GetLastError=" + std::to_string(code) + ")";
            return false;
        }

        WNDCLASSEXW description{};
        description.cbSize = static_cast<UINT>(sizeof(description));
        description.lpfnWndProc = probe_window_proc;
        description.hInstance = instance;
        description.lpszClassName = kWindowClass;

        class_atom = RegisterClassExW(&description);
        if (class_atom == 0)
        {
            const DWORD code = GetLastError();
            if (code != ERROR_CLASS_ALREADY_EXISTS)
            {
                error = "RegisterClassExW failed (GetLastError=" + std::to_string(code) + ")";
                return false;
            }
        }

        handle = CreateWindowExW(0, kWindowClass, L"fnv64 d3d9 probe", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                 static_cast<int>(kProbeSize), static_cast<int>(kProbeSize), nullptr, nullptr, instance,
                                 nullptr);
        if (handle == nullptr)
        {
            const DWORD code = GetLastError();
            error = "CreateWindowExW failed (GetLastError=" + std::to_string(code) + ")";
            return false;
        }
        return true;
    }

    HINSTANCE instance = nullptr;
    HWND handle = nullptr;
    ATOM class_atom = 0;
};

struct ProbeVertex
{
    float x;
    float y;
    float z;
    D3DCOLOR colour;
};

static_assert(sizeof(ProbeVertex) == 16, "D3DFVF_XYZ | D3DFVF_DIFFUSE expects tightly packed 16-byte vertices");
} // namespace

bool render_offscreen_triangle(ProbeImage& image, std::string& error)
{
    error.clear();

    ProbeWindow window;
    if (!window.create(error))
        return false;

    ComPtr<IDirect3D9> d3d;
    d3d.adopt(Direct3DCreate9(D3D_SDK_VERSION));
    if (d3d.get() == nullptr)
    {
        error = "Direct3DCreate9 failed: no D3D9 runtime";
        return false;
    }

    D3DPRESENT_PARAMETERS present{};
    present.BackBufferWidth = static_cast<UINT>(kProbeSize);
    present.BackBufferHeight = static_cast<UINT>(kProbeSize);
    present.BackBufferFormat = D3DFMT_X8R8G8B8;
    present.BackBufferCount = 1;
    present.MultiSampleType = D3DMULTISAMPLE_NONE;
    present.SwapEffect = D3DSWAPEFFECT_DISCARD;
    present.hDeviceWindow = window.handle;
    present.Windowed = TRUE;
    present.EnableAutoDepthStencil = FALSE;
    present.FullScreen_RefreshRateInHz = D3DPRESENT_RATE_DEFAULT;
    present.PresentationInterval = D3DPRESENT_INTERVAL_IMMEDIATE;

    ComPtr<IDirect3DDevice9> device;
    HRESULT result = D3DERR_NOTAVAILABLE;
    const DWORD behaviours[] = {D3DCREATE_HARDWARE_VERTEXPROCESSING, D3DCREATE_MIXED_VERTEXPROCESSING,
                                D3DCREATE_SOFTWARE_VERTEXPROCESSING};
    for (const DWORD behaviour : behaviours)
    {
        // CreateDevice may rewrite the presentation parameters, so each attempt gets its own copy.
        D3DPRESENT_PARAMETERS attempt = present;
        IDirect3DDevice9* created = nullptr;
        result = d3d->CreateDevice(D3DADAPTER_DEFAULT, D3DDEVTYPE_HAL, window.handle,
                                   behaviour | D3DCREATE_FPU_PRESERVE, &attempt, &created);
        if (SUCCEEDED(result))
        {
            device.adopt(created);
            break;
        }
    }
    if (device.get() == nullptr)
    {
        error = step_failed("IDirect3D9::CreateDevice", result);
        return false;
    }

    ComPtr<IDirect3DTexture9> render_target;
    result = device->CreateTexture(kProbeSize, kProbeSize, 1, D3DUSAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT,
                                   render_target.put(), nullptr);
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::CreateTexture", result);
        return false;
    }

    ComPtr<IDirect3DSurface9> system_surface;
    result = device->CreateOffscreenPlainSurface(kProbeSize, kProbeSize, D3DFMT_X8R8G8B8, D3DPOOL_SYSTEMMEM,
                                                 system_surface.put(), nullptr);
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::CreateOffscreenPlainSurface", result);
        return false;
    }

    ComPtr<IDirect3DVertexBuffer9> vertices;
    result = device->CreateVertexBuffer(static_cast<UINT>(3 * sizeof(ProbeVertex)), D3DUSAGE_WRITEONLY,
                                        D3DFVF_XYZ | D3DFVF_DIFFUSE, D3DPOOL_MANAGED, vertices.put(), nullptr);
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::CreateVertexBuffer", result);
        return false;
    }

    void* mapped = nullptr;
    result = vertices->Lock(0, 0, &mapped, 0);
    if (FAILED(result))
    {
        error = step_failed("IDirect3DVertexBuffer9::Lock", result);
        return false;
    }
    if (mapped == nullptr)
    {
        vertices->Unlock();
        error = "IDirect3DVertexBuffer9::Lock returned no memory";
        return false;
    }
    {
        const D3DCOLOR red = D3DCOLOR_XRGB(255, 0, 0);
        auto* vertex = static_cast<ProbeVertex*>(mapped);
        // Clip-space triangle around the origin; it comfortably covers the centre pixel.
        vertex[0] = {-0.5f, -0.5f, 0.5f, red};
        vertex[1] = {0.5f, -0.5f, 0.5f, red};
        vertex[2] = {0.0f, 0.5f, 0.5f, red};
    }
    vertices->Unlock();

    ComPtr<IDirect3DSurface9> target_surface;
    result = render_target->GetSurfaceLevel(0, target_surface.put());
    if (FAILED(result))
    {
        error = step_failed("IDirect3DTexture9::GetSurfaceLevel", result);
        return false;
    }

    result = device->SetRenderTarget(0, target_surface.get());
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::SetRenderTarget", result);
        return false;
    }

    D3DVIEWPORT9 viewport{0, 0, static_cast<DWORD>(kProbeSize), static_cast<DWORD>(kProbeSize), 0.0f, 1.0f};
    result = device->SetViewport(&viewport);
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::SetViewport", result);
        return false;
    }

    result = device->Clear(0, nullptr, D3DCLEAR_TARGET, D3DCOLOR_XRGB(0, 0, 0), 1.0f, 0);
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::Clear", result);
        return false;
    }

    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_LIGHTING, FALSE);
    device->SetTexture(0, nullptr);
    device->SetTextureStageState(0, D3DTSS_COLOROP, D3DTOP_SELECTARG1);
    device->SetTextureStageState(0, D3DTSS_COLORARG1, D3DTA_DIFFUSE);

    result = device->SetFVF(D3DFVF_XYZ | D3DFVF_DIFFUSE);
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::SetFVF", result);
        return false;
    }

    result = device->SetStreamSource(0, vertices.get(), 0, sizeof(ProbeVertex));
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::SetStreamSource", result);
        return false;
    }

    result = device->BeginScene();
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::BeginScene", result);
        return false;
    }
    const HRESULT draw_result = device->DrawPrimitive(D3DPT_TRIANGLELIST, 0, 1);
    const HRESULT scene_result = device->EndScene();
    if (FAILED(draw_result))
    {
        error = step_failed("IDirect3DDevice9::DrawPrimitive", draw_result);
        return false;
    }
    if (FAILED(scene_result))
    {
        error = step_failed("IDirect3DDevice9::EndScene", scene_result);
        return false;
    }

    result = device->GetRenderTargetData(target_surface.get(), system_surface.get());
    if (FAILED(result))
    {
        error = step_failed("IDirect3DDevice9::GetRenderTargetData", result);
        return false;
    }

    // Put the back buffer back before the render target is released, so teardown never drops a bound surface.
    ComPtr<IDirect3DSurface9> back_buffer;
    if (SUCCEEDED(device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back_buffer.put())))
        device->SetRenderTarget(0, back_buffer.get());

    D3DLOCKED_RECT locked{};
    result = system_surface->LockRect(&locked, nullptr, D3DLOCK_READONLY);
    if (FAILED(result))
    {
        error = step_failed("IDirect3DSurface9::LockRect", result);
        return false;
    }
    if (locked.pBits == nullptr)
    {
        system_surface->UnlockRect();
        error = "IDirect3DSurface9::LockRect returned no memory";
        return false;
    }

    image.width = kProbeSize;
    image.height = kProbeSize;
    image.rgba.assign(static_cast<std::size_t>(kProbeSize) * kProbeSize * 4, 0);
    const auto* source = static_cast<const std::uint8_t*>(locked.pBits);
    for (std::uint32_t y = 0; y < kProbeSize; ++y)
    {
        const auto* row = source + static_cast<std::ptrdiff_t>(y) * locked.Pitch;
        for (std::uint32_t x = 0; x < kProbeSize; ++x)
        {
            // D3DFMT_X8R8G8B8 is B, G, R, X in little-endian memory; ProbeImage wants R, G, B, A.
            const auto* pixel = row + static_cast<std::size_t>(x) * 4;
            auto* out = image.rgba.data() + (static_cast<std::size_t>(y) * kProbeSize + x) * 4;
            out[0] = pixel[2];
            out[1] = pixel[1];
            out[2] = pixel[0];
            out[3] = 0xFF;
        }
    }
    system_surface->UnlockRect();
    return true;
}

bool probe_centre_is_red(const ProbeImage& image)
{
    if (image.width < 2 || image.height < 2)
        return false;
    if (image.rgba.size() < static_cast<std::size_t>(image.width) * image.height * 4)
        return false;

    const auto pixel = [&image](std::uint32_t x, std::uint32_t y) {
        return image.rgba.data() + (static_cast<std::size_t>(y) * image.width + x) * 4;
    };
    const std::uint8_t* centre = pixel(image.width / 2, image.height / 2);
    const std::uint8_t* corner = pixel(0, 0);
    return centre[0] == 255 && centre[1] == 0 && centre[2] == 0 && corner[0] == 0 && corner[1] == 0 &&
           corner[2] == 0;
}
