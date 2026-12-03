#include <windows.h>
#include <d3d11.h>
#include <dcomp.h>

static ID3D11DeviceContext *context;
static IDCompositionDevice *device;
static IDCompositionTarget *target;
static IDCompositionVisual *visual;
static IDCompositionSurface *surface;

template<class T> static void release(T *&object)
{
    if (object) object->Release();
    object = NULL;
}

extern "C" void lobby_visual_end()
{
    if (target) target->SetRoot(NULL);
    if (device) device->Commit();
    release(visual);
    release(surface);
    release(target);
    release(device);
    release(context);
}

extern "C" BOOL lobby_visual_begin(HWND game, int width, int height)
{
    ID3D11Device *graphics = NULL;
    IDXGIDevice *dxgi = NULL;
    HRESULT hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_HARDWARE, NULL,
        D3D11_CREATE_DEVICE_BGRA_SUPPORT, NULL, 0, D3D11_SDK_VERSION, &graphics, NULL, &context);
    if (FAILED(hr))
        hr = D3D11CreateDevice(NULL, D3D_DRIVER_TYPE_WARP, NULL, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            NULL, 0, D3D11_SDK_VERSION, &graphics, NULL, &context);
    if (SUCCEEDED(hr)) hr = graphics->QueryInterface(__uuidof(IDXGIDevice), (void **)&dxgi);
    if (SUCCEEDED(hr)) hr = DCompositionCreateDevice(dxgi, __uuidof(IDCompositionDevice), (void **)&device);
    release(dxgi);
    release(graphics);

    D2D_MATRIX_3X2_F scale = { width / 640.f, 0, 0, height / 480.f, 0, 0 };
    if (SUCCEEDED(hr)) hr = device->CreateTargetForHwnd(game, TRUE, &target);
    if (SUCCEEDED(hr)) hr = device->CreateVisual(&visual);
    // GDI text has valid RGB even when its reserved fourth byte is zero.
    if (SUCCEEDED(hr)) hr = device->CreateSurface(640, 480, DXGI_FORMAT_B8G8R8A8_UNORM,
        DXGI_ALPHA_MODE_IGNORE, &surface);
    if (SUCCEEDED(hr)) hr = visual->SetContent(surface);
    if (SUCCEEDED(hr)) hr = visual->SetTransform(scale);
    if (SUCCEEDED(hr)) hr = target->SetRoot(visual);
    if (SUCCEEDED(hr)) hr = device->Commit();
    if (FAILED(hr)) lobby_visual_end();
    return SUCCEEDED(hr);
}

extern "C" BOOL lobby_visual_present(const void *pixels)
{
    ID3D11Texture2D *texture = NULL;
    IDXGISurface *update = NULL;
    POINT origin;
    if (!surface || FAILED(surface->BeginDraw(NULL, __uuidof(IDXGISurface), (void **)&update, &origin)))
        return FALSE;
    D3D11_BOX box = { (UINT)origin.x, (UINT)origin.y, 0, (UINT)origin.x + 640, (UINT)origin.y + 480, 1 };
    HRESULT hr = update->QueryInterface(__uuidof(ID3D11Texture2D), (void **)&texture);
    if (SUCCEEDED(hr)) context->UpdateSubresource(texture, 0, &box, pixels, 640 * 4, 0);
    release(update);
    release(texture);
    return SUCCEEDED(surface->EndDraw()) && SUCCEEDED(hr) && SUCCEEDED(device->Commit());
}
