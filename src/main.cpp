#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <wincodec.h>

#include <algorithm>
#include <cstdarg>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

static const wchar_t* kClassName = L"RedshiftGridSaverWindow";
static const wchar_t* kTitle = L"Redshift Grid";

static const char* kShaderSource = R"(cbuffer FrameData : register(b0)
{
    float2 resolution;
    float timeValue;
    float detailScale;
    float4 reserved;
};

Texture2D artTexture : register(t0);
Texture2D glyphTexture : register(t1);
Texture2D glyphIndexTexture : register(t2);
SamplerState artSampler : register(s0);
SamplerState glyphSampler : register(s1);

struct VSOutput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

VSOutput VSMain(uint vertexId : SV_VertexID)
{
    VSOutput output;
    float2 uv = float2((vertexId << 1) & 2, vertexId & 2);
    output.position = float4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
    output.uv = uv;
    return output;
}

float4 PSMain(VSOutput input) : SV_TARGET
{
    float2 uv = input.uv;
    float2 frag = uv * resolution;
    float aspect = resolution.x / max(resolution.y, 1.0);
    float t = timeValue;

    float3 crimson = float3(1.0, 0.012, 0.105);
    float3 magenta = float3(0.82, 0.018, 0.33);
    float3 driedBlood = float3(0.16, 0.008, 0.027);

    float leftMass = 1.0 - smoothstep(0.05, 0.92, uv.x);
    float lowMass = 1.0 - smoothstep(0.05, 0.80, uv.y);
    float verticalHaze = 0.35 + 0.65 * (1.0 - uv.y);
    float3 col = float3(0.0035, 0.002, 0.0055);
    col += driedBlood * leftMass * verticalHaze * 0.30;
    col += magenta * lowMass * leftMass * 0.045;

    float panelStart = aspect >= 1.15 ? 0.30 : 0.0;
    float panelWidth = resolution.x * (1.0 - panelStart);
    float panelHeight = resolution.y;
    float2 panelUv = float2((uv.x - panelStart) / max(1.0 - panelStart, 0.001), uv.y);

    float texW = max(reserved.x, 1.0);
    float texH = max(reserved.y, 1.0);
    float coverScale = max(panelWidth / texW, panelHeight / texH);
    float2 visible = float2(panelWidth / (texW * coverScale), panelHeight / (texH * coverScale));
    float2 objectPosition = reserved.zw;
    float2 imageOrigin = objectPosition * (1.0 - visible);
    float2 artUv = imageOrigin + panelUv * visible;
    float inPanel = step(panelStart, uv.x);
    float3 art = float3(0.0, 0.0, 0.0);
    if (inPanel > 0.5)
        art = artTexture.Sample(artSampler, artUv).rgb;

    float sideMask = saturate(panelUv.x / 0.46);
    sideMask = sideMask * sideMask * (3.0 - 2.0 * sideMask);
    float artAlpha = sideMask * inPanel;
    col = lerp(col, art, artAlpha);

    float redEnergy = saturate(art.r - max(art.g, art.b) * 0.70) * artAlpha;
    col += crimson * redEnergy * 0.040;

    float cellStep = 11.0 * max(detailScale, 0.01);
    float2 cell = floor(frag / cellStep);
    float2 local = frac(frag / cellStep);
    float2 indexUv = (cell + 0.5) / float2(1024.0, 256.0);
    float glyphIndex = glyphIndexTexture.Sample(glyphSampler, indexUv).r * 15.0;
    float glyphSlot = floor(glyphIndex + 0.5);
    float2 atlasTexel = float2(glyphSlot * 22.0 + 0.5 + local.x * 21.0, 0.5 + local.y * 21.0);
    float2 atlasUv = atlasTexel / float2(352.0, 22.0);
    float glyph = glyphTexture.Sample(artSampler, atlasUv).r;
    float3 glyphColor = float3(0.212, 0.212, 0.212);
    col = lerp(col, glyphColor, glyph * 0.82);

    uint scanY = (uint)floor(frag.y);
    float scanline = (scanY % 3u) == 0u ? 0.82 : 1.0;
    col *= scanline;

    float vignette = 1.0 - smoothstep(0.30, 1.02, length((uv - 0.5) * float2(aspect, 1.0)));
    col *= 0.42 + vignette * 0.72;

    return float4(saturate(col), 1.0);
}
)";


static inline float FastSin(float x)
{
    constexpr float pi = 3.14159265358979323846f;
    constexpr float twoPi = 2.0f * pi;
    x -= twoPi * std::floor(x / twoPi + 0.5f);
    if (x > pi * 0.5f)
        x = pi - x;
    else if (x < -pi * 0.5f)
        x = -pi - x;
    const float x2 = x * x;
    return x * (1.0f + x2 * (-1.6666667163e-01f + x2 * (8.3333337680e-03f + x2 * (-1.9841270114e-04f + x2 * 2.7557314297e-06f))));
}


static FILE* g_debugLog = nullptr;

static void DebugLog(const char* fmt, ...)
{
    if (!g_debugLog)
        return;
    va_list args;
    va_start(args, fmt);
    vfprintf(g_debugLog, fmt, args);
    va_end(args);
    fflush(g_debugLog);
}

template <typename T>
static void ReleaseCom(T*& value)
{
    if (value)
    {
        value->Release();
        value = nullptr;
    }
}

struct FrameCB
{
    float resolution[2];
    float time;
    float detailScale;
    float reserved[4];
};

struct Renderer
{
    HWND hwnd = nullptr;
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* context = nullptr;
    IDXGISwapChain* swapChain = nullptr;
    ID3D11RenderTargetView* targetView = nullptr;
    ID3D11VertexShader* vertexShader = nullptr;
    ID3D11PixelShader* pixelShader = nullptr;
    ID3D11Buffer* frameBuffer = nullptr;
    ID3D11ShaderResourceView* artView = nullptr;
    ID3D11ShaderResourceView* glyphView = nullptr;
    ID3D11Texture2D* glyphIndexTexture = nullptr;
    ID3D11ShaderResourceView* glyphIndexView = nullptr;
    ID3D11SamplerState* artSampler = nullptr;
    ID3D11SamplerState* glyphSampler = nullptr;
    float artWidth = 1.0f;
    float artHeight = 1.0f;
    float glyphWidth = 1.0f;
    float glyphHeight = 1.0f;
    float renderScale = 1.0f;
    double targetFrameSeconds = 1.0 / 60.0;
    UINT width = 0;
    UINT height = 0;
    HRESULT lastResizeResult = S_OK;
    float glyphTimeOffset = 20.0f;
    float lastGlyphUpdateTime = -1.0f;

    bool Initialize(HWND window);
    bool CreateDeviceAndSwapChain(D3D_DRIVER_TYPE driverType, DXGI_SWAP_CHAIN_DESC& desc);
    bool CreateShaders();
    bool CreateTextureFromResource(int resourceId, ID3D11ShaderResourceView** resourceView, float* outWidth, float* outHeight, bool alphaOnly = false);
    bool CreateArtTexture();
    bool CreateGlyphIndexTexture();
    void UpdateGlyphIndexTexture(float elapsedSeconds);
    void Shutdown();
    void Resize(UINT newWidth, UINT newHeight);
    bool Render(float elapsedSeconds);
    void RenderToTarget(ID3D11RenderTargetView* rtv, UINT targetWidth, UINT targetHeight, float elapsedSeconds);
    bool CaptureToPng(const wchar_t* path);
    bool RenderOffscreenShot(UINT shotWidth, UINT shotHeight, float elapsedSeconds, const wchar_t* path);
};

bool Renderer::CreateDeviceAndSwapChain(D3D_DRIVER_TYPE driverType, DXGI_SWAP_CHAIN_DESC& desc)
{
    D3D_FEATURE_LEVEL requested[] = {D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL actual = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr,
        driverType,
        nullptr,
        0,
        requested,
        1,
        D3D11_SDK_VERSION,
        &desc,
        &swapChain,
        &device,
        &actual,
        &context);
    DebugLog("CreateDeviceAndSwapChain type=%d hr=%08lx\n", (int)driverType, (unsigned long)hr);
    return SUCCEEDED(hr);
}

bool Renderer::CreateShaders()
{
    UINT flags = D3DCOMPILE_OPTIMIZATION_LEVEL3;
    ID3DBlob* vsBlob = nullptr;
    ID3DBlob* psBlob = nullptr;
    ID3DBlob* errorBlob = nullptr;

    HRESULT hr = D3DCompile(
        kShaderSource,
        std::strlen(kShaderSource),
        "RedshiftGridShader",
        nullptr,
        nullptr,
        "VSMain",
        "vs_5_0",
        flags,
        0,
        &vsBlob,
        &errorBlob);

    if (FAILED(hr))
    {
        if (errorBlob)
        {
            MessageBoxA(nullptr, static_cast<const char*>(errorBlob->GetBufferPointer()), "Redshift Grid vertex shader error", MB_ICONERROR | MB_OK);
            errorBlob->Release();
        }
        return false;
    }

    hr = D3DCompile(
        kShaderSource,
        std::strlen(kShaderSource),
        "RedshiftGridShader",
        nullptr,
        nullptr,
        "PSMain",
        "ps_5_0",
        flags,
        0,
        &psBlob,
        &errorBlob);

    if (FAILED(hr))
    {
        if (errorBlob)
        {
            MessageBoxA(nullptr, static_cast<const char*>(errorBlob->GetBufferPointer()), "Redshift Grid pixel shader error", MB_ICONERROR | MB_OK);
            errorBlob->Release();
        }
        ReleaseCom(vsBlob);
        return false;
    }

    hr = device->CreateVertexShader(vsBlob->GetBufferPointer(), vsBlob->GetBufferSize(), nullptr, &vertexShader);
    if (SUCCEEDED(hr))
        hr = device->CreatePixelShader(psBlob->GetBufferPointer(), psBlob->GetBufferSize(), nullptr, &pixelShader);

    ReleaseCom(vsBlob);
    ReleaseCom(psBlob);
    if (FAILED(hr))
        return false;

    D3D11_BUFFER_DESC bufferDesc = {};
    bufferDesc.ByteWidth = sizeof(FrameCB);
    bufferDesc.Usage = D3D11_USAGE_DYNAMIC;
    bufferDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bufferDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(device->CreateBuffer(&bufferDesc, nullptr, &frameBuffer));
}

bool Renderer::CreateTextureFromResource(int resourceId, ID3D11ShaderResourceView** resourceView, float* outWidth, float* outHeight, bool alphaOnly)
{
    UINT imageWidth = 1;
    UINT imageHeight = 1;
    std::vector<unsigned char> pixels(4, 0);

    HRSRC resourceInfo = FindResourceW(nullptr, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
    HGLOBAL resourceData = resourceInfo ? LoadResource(nullptr, resourceInfo) : nullptr;
    void* resourceBytes = resourceData ? LockResource(resourceData) : nullptr;
    DWORD resourceSize = resourceInfo ? SizeofResource(nullptr, resourceInfo) : 0;

    IWICImagingFactory* factory = nullptr;
    IStream* stream = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICFormatConverter* converter = nullptr;

    if (resourceBytes && resourceSize)
        stream = SHCreateMemStream(static_cast<const BYTE*>(resourceBytes), resourceSize);

    HRESULT hr = stream ? CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)) : E_FAIL;
    if (SUCCEEDED(hr))
        hr = factory->CreateDecoderFromStream(stream, nullptr, WICDecodeMetadataCacheOnLoad, &decoder);
    if (SUCCEEDED(hr))
        hr = decoder->GetFrame(0, &frame);
    if (SUCCEEDED(hr))
        hr = factory->CreateFormatConverter(&converter);
    if (SUCCEEDED(hr))
        hr = converter->Initialize(frame, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom);
    if (SUCCEEDED(hr))
        hr = converter->GetSize(&imageWidth, &imageHeight);
    if (SUCCEEDED(hr) && imageWidth && imageHeight)
    {
        UINT stride = imageWidth * 4;
        pixels.resize(static_cast<size_t>(stride) * imageHeight);
        hr = converter->CopyPixels(nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data());
    }

    ReleaseCom(converter);
    ReleaseCom(frame);
    ReleaseCom(decoder);
    ReleaseCom(factory);
    ReleaseCom(stream);

    if (FAILED(hr) || pixels.empty())
    {
        imageWidth = 1;
        imageHeight = 1;
        pixels.assign(4, 0);
    }

    UINT bytesPerPixel = 4;
    if (alphaOnly && imageWidth && imageHeight)
    {
        std::vector<unsigned char> alphaPixels(static_cast<size_t>(imageWidth) * imageHeight);
        for (size_t i = 0; i < alphaPixels.size(); i++)
            alphaPixels[i] = pixels[i * 4 + 3];
        pixels.swap(alphaPixels);
        bytesPerPixel = 1;
    }

    D3D11_TEXTURE2D_DESC textureDesc = {};
    textureDesc.Width = imageWidth;
    textureDesc.Height = imageHeight;
    textureDesc.MipLevels = 1;
    textureDesc.ArraySize = 1;
    textureDesc.Format = alphaOnly ? DXGI_FORMAT_R8_UNORM : DXGI_FORMAT_B8G8R8A8_UNORM;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.Usage = D3D11_USAGE_IMMUTABLE;
    textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initialData = {};
    initialData.pSysMem = pixels.data();
    initialData.SysMemPitch = imageWidth * bytesPerPixel;

    ID3D11Texture2D* texture = nullptr;
    hr = device->CreateTexture2D(&textureDesc, &initialData, &texture);
    if (FAILED(hr))
        return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc = {};
    viewDesc.Format = textureDesc.Format;
    viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    viewDesc.Texture2D.MipLevels = 1;
    hr = device->CreateShaderResourceView(texture, &viewDesc, resourceView);
    texture->Release();
    if (FAILED(hr))
        return false;

    *outWidth = static_cast<float>(imageWidth);
    *outHeight = static_cast<float>(imageHeight);
    return true;
}

bool Renderer::CreateArtTexture()
{
    if (!CreateTextureFromResource(101, &artView, &artWidth, &artHeight))
        return false;
    if (!CreateTextureFromResource(102, &glyphView, &glyphWidth, &glyphHeight, true))
        return false;

    D3D11_SAMPLER_DESC samplerDesc = {};
    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    samplerDesc.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(device->CreateSamplerState(&samplerDesc, &artSampler)))
        return false;

    samplerDesc.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
    samplerDesc.AddressU = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.AddressV = D3D11_TEXTURE_ADDRESS_WRAP;
    samplerDesc.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    return SUCCEEDED(device->CreateSamplerState(&samplerDesc, &glyphSampler));
}

bool Renderer::CreateGlyphIndexTexture()
{
    D3D11_TEXTURE2D_DESC textureDesc = {};
    textureDesc.Width = 1024;
    textureDesc.Height = 256;
    textureDesc.MipLevels = 1;
    textureDesc.ArraySize = 1;
    textureDesc.Format = DXGI_FORMAT_R8_UNORM;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.Usage = D3D11_USAGE_DYNAMIC;
    textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    textureDesc.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;

    if (FAILED(device->CreateTexture2D(&textureDesc, nullptr, &glyphIndexTexture)))
        return false;

    D3D11_SHADER_RESOURCE_VIEW_DESC viewDesc = {};
    viewDesc.Format = textureDesc.Format;
    viewDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    viewDesc.Texture2D.MipLevels = 1;
    return SUCCEEDED(device->CreateShaderResourceView(glyphIndexTexture, &viewDesc, &glyphIndexView));
}

void Renderer::UpdateGlyphIndexTexture(float elapsedSeconds)
{
    if (!glyphIndexTexture || !context)
        return;
    if (lastGlyphUpdateTime >= 0.0f && elapsedSeconds - lastGlyphUpdateTime < 1.0f / 30.0f)
        return;
    lastGlyphUpdateTime = elapsedSeconds;

    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (FAILED(context->Map(glyphIndexTexture, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
        return;

    const float scale = renderScale > 0.01f ? renderScale : 1.0f;
    const float sourceWidth = static_cast<float>(width) / scale;
    const float sourceHeight = static_cast<float>(height) / scale;
    const UINT gridWidth = std::min(1024u, static_cast<UINT>(std::ceil(sourceWidth / 11.0f)) + 1u);
    const UINT gridHeight = std::min(256u, static_cast<UINT>(std::ceil(sourceHeight / 11.0f)) + 1u);
    const float centerX = sourceWidth * 0.5f;
    const float centerY = sourceHeight * 0.5f;

    float phase = glyphTimeOffset + elapsedSeconds;
    phase = std::fmod(phase, 1256.6370614359172f);

    constexpr float pi = 3.14159265358979323846f;
    for (UINT y = 0; y < gridHeight; y++)
    {
        unsigned char* row = static_cast<unsigned char*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch;
        const float py = y * 11.0f + 5.5f;
        const float dy = py - centerY;
        for (UINT x = 0; x < gridWidth; x++)
        {
            const float px = x * 11.0f + 5.5f;
            const float dx = px - centerX;
            const float radius = std::sqrt(dx * dx + dy * dy);
            const float interference =
                FastSin((radius - phase) * 0.01f) +
                FastSin((radius - 10.0f * phase) * 0.01f + pi / 3.0f) +
                FastSin((radius - 3.0f * phase) * 0.005f + 2.0f * pi / 3.0f) +
                FastSin((radius - 4.0f * phase) * 0.01f + pi / 2.0f);
            const float normalized = (interference / 4.0f + 1.0f) * 0.5f;
            int index = static_cast<int>(std::floor(std::pow(normalized, 0.9f) * 16.0f));
            index = index < 0 ? 0 : (index > 15 ? 15 : index);
            row[x] = static_cast<unsigned char>(index * 17);
        }
    }

    context->Unmap(glyphIndexTexture, 0);
}

bool Renderer::Initialize(HWND window)
{
    DebugLog("Renderer::Initialize entered\n\n");
    hwnd = window;
    RECT rc = {};
    GetClientRect(hwnd, &rc);
    width = static_cast<UINT>(rc.right - rc.left);
    height = static_cast<UINT>(rc.bottom - rc.top);
    if (!width || !height)
        return false;

    DXGI_SWAP_CHAIN_DESC desc = {};
    desc.BufferDesc.Width = width;
    desc.BufferDesc.Height = height;
    desc.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferDesc.RefreshRate.Numerator = 0;
    desc.BufferDesc.RefreshRate.Denominator = 0;
    desc.SampleDesc.Count = 1;
    desc.SampleDesc.Quality = 0;
    desc.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.BufferCount = 2;
    desc.OutputWindow = hwnd;
    desc.Windowed = TRUE;
    // Flip-model swapchains never composite into WS_CHILD windows; the
    // embedded preview (/p) must use the bitblt presentation model.
    bool embeddedChild = (GetWindowLongW(hwnd, GWL_STYLE) & WS_CHILD) != 0;
    desc.SwapEffect = embeddedChild ? DXGI_SWAP_EFFECT_SEQUENTIAL : DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
    desc.Flags = 0;

    DebugLog("Initialize hwnd=%p child=%d client=%ux%u\n", (void*)hwnd, embeddedChild ? 1 : 0, width, height);
    if (!CreateDeviceAndSwapChain(D3D_DRIVER_TYPE_HARDWARE, desc))
    {
        Shutdown();
        if (!CreateDeviceAndSwapChain(D3D_DRIVER_TYPE_WARP, desc))
        {
            DebugLog("device creation failed entirely\n");
            return false;
        }
    }

    if (!CreateShaders())
    {
        DebugLog("CreateShaders failed\n");
        return false;
    }
    if (!CreateArtTexture())
    {
        DebugLog("CreateArtTexture failed\n");
        return false;
    }
    if (!CreateGlyphIndexTexture())
    {
        DebugLog("CreateGlyphIndexTexture failed\n");
        return false;
    }
    glyphTimeOffset = 8.0f + static_cast<float>(GetTickCount() % 30000) / 1000.0f;

    ID3D11Texture2D* backBuffer = nullptr;
    HRESULT hr = swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (FAILED(hr))
        return false;
    hr = device->CreateRenderTargetView(backBuffer, nullptr, &targetView);
    backBuffer->Release();
    return SUCCEEDED(hr);
}

void Renderer::Shutdown()
{
    if (context)
        context->ClearState();
    ReleaseCom(glyphSampler);
    ReleaseCom(glyphIndexView);
    ReleaseCom(glyphIndexTexture);
    ReleaseCom(glyphView);
    ReleaseCom(artSampler);
    ReleaseCom(artView);
    ReleaseCom(frameBuffer);
    ReleaseCom(pixelShader);
    ReleaseCom(vertexShader);
    ReleaseCom(targetView);
    ReleaseCom(swapChain);
    ReleaseCom(context);
    ReleaseCom(device);
}

void Renderer::Resize(UINT newWidth, UINT newHeight)
{
    if (!newWidth || !newHeight || !swapChain)
        return;

    UINT targetWidth = static_cast<UINT>(newWidth * renderScale + 0.5f);
    UINT targetHeight = static_cast<UINT>(newHeight * renderScale + 0.5f);
    targetWidth = targetWidth ? targetWidth : 1;
    targetHeight = targetHeight ? targetHeight : 1;
    if (targetWidth == width && targetHeight == height && targetView)
        return;

    if (context)
    {
        context->OMSetRenderTargets(0, nullptr, nullptr);
        context->Flush();
    }
    ReleaseCom(targetView);
    HRESULT hr = swapChain->ResizeBuffers(0, targetWidth, targetHeight, DXGI_FORMAT_UNKNOWN, 0);
    lastResizeResult = hr;
    if (FAILED(hr))
        return;

    width = targetWidth;
    height = targetHeight;

    ID3D11Texture2D* backBuffer = nullptr;
    hr = swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (SUCCEEDED(hr))
    {
        device->CreateRenderTargetView(backBuffer, nullptr, &targetView);
        backBuffer->Release();
    }
}

bool Renderer::Render(float elapsedSeconds)
{
    if (!device || !context || !swapChain)
        return false;

    RECT rc = {};
    GetClientRect(hwnd, &rc);
    UINT clientWidth = static_cast<UINT>(rc.right - rc.left);
    UINT clientHeight = static_cast<UINT>(rc.bottom - rc.top);
    if (!clientWidth || !clientHeight)
        return true;
    Resize(clientWidth, clientHeight);
    UpdateGlyphIndexTexture(elapsedSeconds);
    if (!targetView)
        return false;

    RenderToTarget(targetView, width, height, elapsedSeconds);

    UINT syncInterval = targetFrameSeconds == 0.0 ? 0u : 1u;
    HRESULT hr = swapChain->Present(syncInterval, 0);
    static int presentLogCounter = 0;
    if ((presentLogCounter++ % 60) == 0)
        DebugLog("Present hr=%08lx frame=%d size=%ux%u\n", (unsigned long)hr, presentLogCounter, width, height);
    return SUCCEEDED(hr) || hr == DXGI_STATUS_OCCLUDED;
}

void Renderer::RenderToTarget(ID3D11RenderTargetView* rtv, UINT targetWidth, UINT targetHeight, float elapsedSeconds)
{
    const float clearColor[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    context->OMSetRenderTargets(1, &rtv, nullptr);
    context->ClearRenderTargetView(rtv, clearColor);

    D3D11_VIEWPORT viewport = {};
    viewport.TopLeftX = 0.0f;
    viewport.TopLeftY = 0.0f;
    viewport.Width = static_cast<float>(targetWidth);
    viewport.Height = static_cast<float>(targetHeight);
    viewport.MinDepth = 0.0f;
    viewport.MaxDepth = 1.0f;
    context->RSSetViewports(1, &viewport);

    D3D11_MAPPED_SUBRESOURCE mapped = {};
    if (SUCCEEDED(context->Map(frameBuffer, 0, D3D11_MAP_WRITE_DISCARD, 0, &mapped)))
    {
        FrameCB* frame = static_cast<FrameCB*>(mapped.pData);
        frame->resolution[0] = static_cast<float>(targetWidth);
        frame->resolution[1] = static_cast<float>(targetHeight);
        frame->time = elapsedSeconds;
        frame->detailScale = renderScale;
        frame->reserved[0] = artWidth;
        frame->reserved[1] = artHeight;
        frame->reserved[2] = 0.60f;
        frame->reserved[3] = 0.30f;
        context->Unmap(frameBuffer, 0);
    }

    context->IASetInputLayout(nullptr);
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    context->VSSetShader(vertexShader, nullptr, 0);
    context->PSSetShader(pixelShader, nullptr, 0);
    context->PSSetConstantBuffers(0, 1, &frameBuffer);
    ID3D11ShaderResourceView* shaderResources[] = {artView, glyphView, glyphIndexView};
    ID3D11SamplerState* samplers[] = {artSampler, glyphSampler};
    context->PSSetShaderResources(0, 3, shaderResources);
    context->PSSetSamplers(0, 2, samplers);
    context->Draw(3, 0);
}

bool Renderer::CaptureToPng(const wchar_t* path)
{
    if (!device || !context || !swapChain || !targetView)
        return false;

    ID3D11Texture2D* backBuffer = nullptr;
    if (FAILED(swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer))))
        return false;

    D3D11_TEXTURE2D_DESC desc = {};
    backBuffer->GetDesc(&desc);
    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    desc.MiscFlags = 0;

    ID3D11Texture2D* staging = nullptr;
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, &staging);
    if (FAILED(hr))
    {
        backBuffer->Release();
        return false;
    }
    context->CopyResource(staging, backBuffer);
    backBuffer->Release();

    D3D11_MAPPED_SUBRESOURCE mapped = {};
    hr = context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr))
    {
        staging->Release();
        return false;
    }

    std::vector<unsigned char> pixels(static_cast<size_t>(desc.Width) * desc.Height * 4);
    for (UINT y = 0; y < desc.Height; y++)
    {
        const unsigned char* src = static_cast<const unsigned char*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch;
        unsigned char* dst = pixels.data() + static_cast<size_t>(y) * desc.Width * 4;
        for (UINT x = 0; x < desc.Width; x++)
        {
            dst[x * 4 + 0] = src[x * 4 + 2];
            dst[x * 4 + 1] = src[x * 4 + 1];
            dst[x * 4 + 2] = src[x * 4 + 0];
            dst[x * 4 + 3] = 255;
        }
    }
    context->Unmap(staging, 0);
    staging->Release();

    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    bool ok = false;

    hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr))
        hr = factory->CreateStream(&stream);
    if (SUCCEEDED(hr))
        hr = stream->InitializeFromFilename(path, GENERIC_WRITE);
    if (SUCCEEDED(hr))
        hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (SUCCEEDED(hr))
        hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr))
        hr = encoder->CreateNewFrame(&frame, nullptr);
    if (SUCCEEDED(hr))
        hr = frame->Initialize(nullptr);
    if (SUCCEEDED(hr))
        hr = frame->SetSize(desc.Width, desc.Height);
    if (SUCCEEDED(hr))
    {
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        hr = frame->SetPixelFormat(&format);
        if (SUCCEEDED(hr) && format == GUID_WICPixelFormat32bppBGRA)
            hr = frame->WritePixels(desc.Height, desc.Width * 4, static_cast<UINT>(pixels.size()), pixels.data());
        else
            hr = E_FAIL;
    }
    if (SUCCEEDED(hr))
        hr = frame->Commit();
    if (SUCCEEDED(hr))
    {
        hr = encoder->Commit();
        ok = SUCCEEDED(hr);
    }

    ReleaseCom(frame);
    ReleaseCom(encoder);
    ReleaseCom(stream);
    ReleaseCom(factory);
    return ok;
}

bool Renderer::RenderOffscreenShot(UINT shotWidth, UINT shotHeight, float elapsedSeconds, const wchar_t* path)
{
    if (!device || !context)
        return false;

    // glyph indices are resolution-dependent; regenerate for the shot size
    UINT savedWidth = width;
    UINT savedHeight = height;
    width = shotWidth;
    height = shotHeight;
    lastGlyphUpdateTime = -1.0f;
    UpdateGlyphIndexTexture(elapsedSeconds);
    width = savedWidth;
    height = savedHeight;

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = shotWidth;
    desc.Height = shotHeight;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;

    ID3D11Texture2D* offscreen = nullptr;
    HRESULT hr = device->CreateTexture2D(&desc, nullptr, &offscreen);
    if (FAILED(hr))
        return false;

    ID3D11RenderTargetView* rtv = nullptr;
    hr = device->CreateRenderTargetView(offscreen, nullptr, &rtv);
    if (FAILED(hr))
    {
        offscreen->Release();
        return false;
    }

    RenderToTarget(rtv, shotWidth, shotHeight, elapsedSeconds);
    rtv->Release();

    desc.Usage = D3D11_USAGE_STAGING;
    desc.BindFlags = 0;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    ID3D11Texture2D* staging = nullptr;
    hr = device->CreateTexture2D(&desc, nullptr, &staging);
    if (FAILED(hr))
    {
        offscreen->Release();
        return false;
    }
    context->CopyResource(staging, offscreen);
    offscreen->Release();

    D3D11_MAPPED_SUBRESOURCE mapped = {};
    hr = context->Map(staging, 0, D3D11_MAP_READ, 0, &mapped);
    if (FAILED(hr))
    {
        staging->Release();
        return false;
    }

    std::vector<unsigned char> pixels(static_cast<size_t>(shotWidth) * shotHeight * 4);
    for (UINT y = 0; y < shotHeight; y++)
    {
        const unsigned char* src = static_cast<const unsigned char*>(mapped.pData) + static_cast<size_t>(y) * mapped.RowPitch;
        unsigned char* dst = pixels.data() + static_cast<size_t>(y) * shotWidth * 4;
        for (UINT x = 0; x < shotWidth; x++)
        {
            dst[x * 4 + 0] = src[x * 4 + 2];
            dst[x * 4 + 1] = src[x * 4 + 1];
            dst[x * 4 + 2] = src[x * 4 + 0];
            dst[x * 4 + 3] = 255;
        }
    }
    context->Unmap(staging, 0);
    staging->Release();

    IWICImagingFactory* factory = nullptr;
    IWICStream* stream = nullptr;
    IWICBitmapEncoder* encoder = nullptr;
    IWICBitmapFrameEncode* frame = nullptr;
    bool ok = false;

    hr = CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr))
        hr = factory->CreateStream(&stream);
    if (SUCCEEDED(hr))
        hr = stream->InitializeFromFilename(path, GENERIC_WRITE);
    if (SUCCEEDED(hr))
        hr = factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder);
    if (SUCCEEDED(hr))
        hr = encoder->Initialize(stream, WICBitmapEncoderNoCache);
    if (SUCCEEDED(hr))
        hr = encoder->CreateNewFrame(&frame, nullptr);
    if (SUCCEEDED(hr))
        hr = frame->Initialize(nullptr);
    if (SUCCEEDED(hr))
        hr = frame->SetSize(shotWidth, shotHeight);
    if (SUCCEEDED(hr))
    {
        WICPixelFormatGUID format = GUID_WICPixelFormat32bppBGRA;
        hr = frame->SetPixelFormat(&format);
        if (SUCCEEDED(hr) && format == GUID_WICPixelFormat32bppBGRA)
            hr = frame->WritePixels(shotHeight, shotWidth * 4, static_cast<UINT>(pixels.size()), pixels.data());
        else
            hr = E_FAIL;
    }
    if (SUCCEEDED(hr))
        hr = frame->Commit();
    if (SUCCEEDED(hr))
    {
        hr = encoder->Commit();
        ok = SUCCEEDED(hr);
    }

    ReleaseCom(frame);
    ReleaseCom(encoder);
    ReleaseCom(stream);
    ReleaseCom(factory);
    return ok;
}

struct ComRuntime
{
    HRESULT hr = E_FAIL;
    ComRuntime()
    {
        hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    }
    ~ComRuntime()
    {
        if (SUCCEEDED(hr))
            CoUninitialize();
    }
};

enum class SaverMode
{
    Run,
    Preview,
    Configure,
    Windowed
};

struct AppState
{
    SaverMode mode = SaverMode::Run;
    Renderer renderer;
    bool rendererReady = false;
    bool mouseInitialized = false;
    POINT initialMouse = {};
    int frameLimit = -1;
    int framesRendered = 0;
    float forcedScale = 0.0f;
    int forcedFps = 0;
    bool uncapped = false;
    bool benchmark = false;
    std::wstring shotPath;
    double shotTime = 8.0;
};

static void EndSaver(AppState* state)
{
    if (state && state->mode == SaverMode::Run)
        PostQuitMessage(0);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    AppState* state = reinterpret_cast<AppState*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (message)
    {
    case WM_CREATE:
    {
        CREATESTRUCTW* create = reinterpret_cast<CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_SETCURSOR:
        if (state && state->mode == SaverMode::Run)
        {
            SetCursor(nullptr);
            return TRUE;
        }
        break;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        EndSaver(state);
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    case WM_MBUTTONDOWN:
    case WM_XBUTTONDOWN:
        EndSaver(state);
        return 0;
    case WM_MOUSEMOVE:
        if (state && state->mode == SaverMode::Run)
        {
            POINT current = {GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
            if (!state->mouseInitialized)
            {
                state->mouseInitialized = true;
                state->initialMouse = current;
            }
            else
            {
                int dx = current.x - state->initialMouse.x;
                int dy = current.y - state->initialMouse.y;
                if ((dx * dx + dy * dy) > 100)
                    EndSaver(state);
            }
        }
        return 0;
    case WM_SIZE:
        if (state && state->rendererReady)
            state->renderer.Resize(static_cast<UINT>(LOWORD(lParam)), static_cast<UINT>(HIWORD(lParam)));
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
}

static std::wstring Lower(std::wstring value)
{
    for (wchar_t& ch : value)
    {
        if (ch >= L'A' && ch <= L'Z')
            ch = static_cast<wchar_t>(ch - L'A' + L'a');
    }
    return value;
}

struct Options
{
    SaverMode mode = SaverMode::Run;
    HWND previewParent = nullptr;
    int frameLimit = -1;
    float forcedScale = 0.0f;
    int forcedFps = 0;
    bool uncapped = false;
    bool benchmark = false;
    int windowWidth = 1280;
    int windowHeight = 720;
    std::wstring shotPath;
    double shotTime = 8.0;
};

static bool ParseHwnd(const wchar_t* text, HWND& output)
{
    if (!text || !*text)
        return false;
    wchar_t* end = nullptr;
    unsigned long long value = wcstoull(text, &end, 0);
    if (end == text)
        return false;
    output = reinterpret_cast<HWND>(static_cast<uintptr_t>(value));
    return output != nullptr;
}

static Options ParseOptions()
{
    Options options;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv)
        return options;

    bool explicitWindowed = false;
    for (int i = 1; i < argc; i++)
    {
        std::wstring arg = Lower(argv[i]);
        if (arg == L"--window" || arg == L"-window")
        {
            explicitWindowed = true;
        }
        else if (arg.rfind(L"--frames=", 0) == 0)
        {
            options.frameLimit = _wtoi(arg.c_str() + 9);
        }
        else if (arg.rfind(L"--scale=", 0) == 0)
        {
            options.forcedScale = static_cast<float>(wcstod(arg.c_str() + 8, nullptr));
        }
        else if (arg.rfind(L"--fps=", 0) == 0)
        {
            options.forcedFps = _wtoi(arg.c_str() + 6);
        }
        else if (arg == L"--uncapped")
        {
            options.uncapped = true;
        }
        else if (arg == L"--bench")
        {
            options.benchmark = true;
        }
        else if (arg == L"--debuglog")
        {
            fopen_s(&g_debugLog, "redshift-debug.log", "w");
            DebugLog("debug log started\n");
        }
        else if (arg.rfind(L"--shot=", 0) == 0)
        {
            options.shotPath = arg.substr(7);
        }
        else if (arg.rfind(L"--shottime=", 0) == 0)
        {
            options.shotTime = wcstod(arg.c_str() + 11, nullptr);
        }
        else if (arg.rfind(L"--size=", 0) == 0)
        {
            std::wstring dims = arg.substr(7);
            size_t sep = dims.find(L'x');
            if (sep != std::wstring::npos)
            {
                int w = _wtoi(dims.substr(0, sep).c_str());
                int h = _wtoi(dims.substr(sep + 1).c_str());
                if (w >= 64 && h >= 64 && w <= 16384 && h <= 16384)
                {
                    options.windowWidth = w;
                    options.windowHeight = h;
                }
            }
        }
        else if ((arg.size() >= 2) && (arg[0] == L'/' || arg[0] == L'-'))
        {
            wchar_t command = arg[1];
            if (command == L's')
                options.mode = SaverMode::Run;
            else if (command == L'c')
                options.mode = SaverMode::Configure;
            else if (command == L'p')
            {
                options.mode = SaverMode::Preview;
                size_t colon = arg.find(L':');
                if (colon != std::wstring::npos)
                    ParseHwnd(arg.c_str() + colon + 1, options.previewParent);
                else if (i + 1 < argc)
                    ParseHwnd(argv[i + 1], options.previewParent);
            }
        }
    }

    if (explicitWindowed || !options.shotPath.empty())
        options.mode = SaverMode::Windowed;

    LocalFree(argv);
    return options;
}

static int ConfigureSaver()
{
    MessageBoxW(
        nullptr,
        L"Redshift Grid is a zero-configuration screensaver.\n\nInstall it, open Screen Saver Settings, choose Redshift Grid, and press Preview.",
        L"Redshift Grid",
        MB_OK | MB_ICONINFORMATION);
    return 0;
}

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    SetProcessDPIAware();
    ComRuntime comRuntime;

    Options options = ParseOptions();
    DebugLog("options parsed mode=%d parent=%p\n\n", (int)options.mode, (void*)options.previewParent);
    if (options.mode == SaverMode::Configure)
        return ConfigureSaver();

    WNDCLASSW wc = {};
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = instance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    wc.lpszClassName = kClassName;
    if (!RegisterClassW(&wc))
    {
        DebugLog("RegisterClassW failed err=%lu\n\n", GetLastError());
        return 1;
    }
    DebugLog("class registered\n\n");

    AppState state;
    state.mode = options.mode;
    state.frameLimit = options.frameLimit;
    state.forcedScale = options.forcedScale;
    state.forcedFps = options.forcedFps;
    state.uncapped = options.uncapped;
    state.benchmark = options.benchmark;
    state.shotPath = options.shotPath;
    state.shotTime = options.shotTime;

    DWORD style = 0;
    DWORD exStyle = 0;
    HWND parent = nullptr;
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;

    if (options.mode == SaverMode::Run)
    {
        x = GetSystemMetrics(SM_XVIRTUALSCREEN);
        y = GetSystemMetrics(SM_YVIRTUALSCREEN);
        width = GetSystemMetrics(SM_CXVIRTUALSCREEN);
        height = GetSystemMetrics(SM_CYVIRTUALSCREEN);
        if (width <= 0 || height <= 0)
        {
            x = 0;
            y = 0;
            width = GetSystemMetrics(SM_CXSCREEN);
            height = GetSystemMetrics(SM_CYSCREEN);
        }
        style = WS_POPUP;
        exStyle = WS_EX_TOPMOST;
    }
    else if (options.mode == SaverMode::Preview)
    {
        if (!options.previewParent || !IsWindow(options.previewParent))
            return 1;
        parent = options.previewParent;
        RECT rc = {};
        GetClientRect(parent, &rc);
        x = 0;
        y = 0;
        width = rc.right - rc.left;
        height = rc.bottom - rc.top;
        style = WS_CHILD;
        exStyle = 0;
    }
    else
    {
        width = options.windowWidth;
        height = options.windowHeight;
        x = CW_USEDEFAULT;
        y = CW_USEDEFAULT;
        style = WS_OVERLAPPEDWINDOW;
        exStyle = 0;
    }

    HWND hwnd = CreateWindowExW(
        exStyle,
        kClassName,
        kTitle,
        style,
        x,
        y,
        width,
        height,
        parent,
        nullptr,
        instance,
        &state);

    DebugLog("CreateWindowEx hwnd=%p err=%lu\n\n", (void*)hwnd, GetLastError());
    if (!hwnd)
        return 1;

    if (options.mode == SaverMode::Run)
    {
        while (ShowCursor(FALSE) >= 0)
        {
        }
    }

    ShowWindow(hwnd, SW_SHOW);
    UpdateWindow(hwnd);
    DebugLog("window shown, initializing renderer\n\n");

    state.rendererReady = state.renderer.Initialize(hwnd);
    if (!state.rendererReady)
    {
        MessageBoxW(hwnd, L"Redshift Grid could not initialize Direct3D 11.", kTitle, MB_ICONERROR | MB_OK);
        DestroyWindow(hwnd);
        return 1;
    }

    if (state.forcedScale > 0.0f)
    {
        state.renderer.renderScale = state.forcedScale > 1.0f ? 1.0f : state.forcedScale;
        RECT clientRect = {};
        GetClientRect(hwnd, &clientRect);
        state.renderer.Resize(static_cast<UINT>(clientRect.right - clientRect.left), static_cast<UINT>(clientRect.bottom - clientRect.top));
    }
    if (state.forcedFps > 0)
        state.renderer.targetFrameSeconds = 1.0 / static_cast<double>(state.forcedFps);
    if (state.uncapped)
        state.renderer.targetFrameSeconds = 0.0;

    if (!state.shotPath.empty())
    {
        bool written = state.renderer.RenderOffscreenShot(
            static_cast<UINT>(options.windowWidth), static_cast<UINT>(options.windowHeight),
            static_cast<float>(state.shotTime), state.shotPath.c_str());
        state.renderer.Shutdown();
        DestroyWindow(hwnd);
        return written ? 0 : 2;
    }

    auto start = std::chrono::steady_clock::now();
    bool running = true;
    MSG msg = {};

    while (running)
    {
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            if (msg.message == WM_QUIT)
            {
                running = false;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }

        if (!running)
            break;

        auto now = std::chrono::steady_clock::now();
        float elapsed = std::chrono::duration<float>(now - start).count();
        if (!state.shotPath.empty())
            elapsed = static_cast<float>(state.shotTime);
        if (!state.renderer.Render(elapsed))
        {
            state.renderer.Shutdown();
            state.rendererReady = state.renderer.Initialize(hwnd);
        }

        state.framesRendered++;
        if (!state.shotPath.empty())
            break;
        if (state.frameLimit > 0 && state.framesRendered >= state.frameLimit)
            break;

        auto frameEnd = std::chrono::steady_clock::now();
        double frameSeconds = std::chrono::duration<double>(frameEnd - now).count();
        if (state.renderer.targetFrameSeconds > 0.0 && frameSeconds < state.renderer.targetFrameSeconds)
        {
            std::this_thread::sleep_for(std::chrono::duration<double>(state.renderer.targetFrameSeconds - frameSeconds));
        }
    }

    state.renderer.Shutdown();
    DestroyWindow(hwnd);

    if (options.mode == SaverMode::Run)
    {
        while (ShowCursor(TRUE) < 0)
        {
        }
    }

    if (state.benchmark)
    {
        auto end = std::chrono::steady_clock::now();
        double seconds = std::chrono::duration<double>(end - start).count();
        FILE* benchFile = nullptr;
        if (_wfopen_s(&benchFile, L"redshift-bench.txt", L"w") == 0 && benchFile)
        {
            fwprintf(benchFile, L"frames=%d seconds=%.3f fps=%.2f width=%u height=%u scale=%.3f\n",
                state.framesRendered,
                seconds,
                seconds > 0.0 ? state.framesRendered / seconds : 0.0,
                state.renderer.width,
                state.renderer.height,
                state.renderer.renderScale,
                static_cast<unsigned>(state.renderer.lastResizeResult));
            fclose(benchFile);
        }
    }

    return 0;
}
