#if defined(OMATH_GLOW_D3D9) || defined(OMATH_GLOW_D3D10) || defined(OMATH_GLOW_D3D11)
#include "omath/glow/d3d10.hpp"
#include "omath/glow/d3d11.hpp"
#include "omath/glow/d3d9.hpp"
#include <d3d10_1.h>
#include <d3d11.h>
#include <gtest/gtest.h>
#include <wrl/client.h>

namespace
{
    using Microsoft::WRL::ComPtr;
    using namespace omath::glow;
    using namespace std::chrono_literals;

#ifdef OMATH_GLOW_D3D9
    TEST(Glow, Direct3D9StencilAndState)
    {
        ComPtr<IDirect3D9> d3d;
        d3d.Attach(Direct3DCreate9(D3D_SDK_VERSION));
        if (!d3d)
            GTEST_SKIP() << "No Direct3D 9 runtime";
        D3DPRESENT_PARAMETERS params{};
        params.BackBufferWidth = 80;
        params.BackBufferHeight = 64;
        params.BackBufferFormat = D3DFMT_A8R8G8B8;
        params.SwapEffect = D3DSWAPEFFECT_DISCARD;
        params.hDeviceWindow = GetDesktopWindow();
        params.Windowed = TRUE;
        ComPtr<IDirect3DDevice9> device;
        if (FAILED(d3d->CreateDevice(0, D3DDEVTYPE_HAL, params.hDeviceWindow, D3DCREATE_HARDWARE_VERTEXPROCESSING,
                                     &params, &device)))
            GTEST_SKIP() << "No desktop Direct3D 9 device";

        const Extent extent{80, 64};
        d3d9::D3d9 backend(*device.Get());
        auto mask = backend.create_mask(extent);
        ComPtr<IDirect3DSurface9> input, scene, depth, readback;
        ASSERT_HRESULT_SUCCEEDED(mask->GetSurfaceLevel(0, &input));
        const RECT shape{30, 22, 50, 42};
        ASSERT_HRESULT_SUCCEEDED(device->ColorFill(input.Get(), nullptr, 0xff000000));
        ASSERT_HRESULT_SUCCEEDED(device->ColorFill(input.Get(), &shape, 0xffffffff));
        ASSERT_HRESULT_SUCCEEDED(device->GetRenderTarget(0, &scene));
        ASSERT_HRESULT_SUCCEEDED(device->CreateDepthStencilSurface(80, 64, D3DFMT_D24S8, D3DMULTISAMPLE_NONE, 0, FALSE,
                                                                   &depth, nullptr));
        ASSERT_HRESULT_SUCCEEDED(device->SetDepthStencilSurface(depth.Get()));
        ASSERT_HRESULT_SUCCEEDED(
                device->CreateOffscreenPlainSurface(80, 64, D3DFMT_A8R8G8B8, D3DPOOL_SYSTEMMEM, &readback, nullptr));
        ASSERT_HRESULT_SUCCEEDED(device->Clear(0, nullptr, D3DCLEAR_STENCIL, 0, 1, 1));
        const D3DRECT cutout{30, 22, 50, 42};
        ASSERT_HRESULT_SUCCEEDED(device->Clear(1, &cutout, D3DCLEAR_STENCIL, 0, 1, 0));
        ASSERT_HRESULT_SUCCEEDED(device->SetRenderState(D3DRS_SCISSORTESTENABLE, TRUE));
        const ClassicGlow glow{{255, 0, 0}};
        const d3d9::Target target{scene.Get(), depth.Get()};
        constexpr DWORD background = 0x7f123456;
        const auto draw = [&](std::optional<GlowStyle> style)
        {
            ASSERT_HRESULT_SUCCEEDED(device->Clear(0, nullptr, D3DCLEAR_TARGET, background, 1, 0));
            ASSERT_HRESULT_SUCCEEDED(device->BeginScene());
            if (style)
                StyledGlow{*style, glow}.render(backend, mask.Get(), target, extent, 1250ms);
            else
                glow.render(backend, mask.Get(), target, extent);
            ASSERT_HRESULT_SUCCEEDED(device->EndScene());
            DWORD scissor = 0;
            ASSERT_HRESULT_SUCCEEDED(device->GetRenderState(D3DRS_SCISSORTESTENABLE, &scissor));
            EXPECT_TRUE(scissor);
            ComPtr<IDirect3DSurface9> restored;
            ASSERT_HRESULT_SUCCEEDED(device->GetRenderTarget(0, &restored));
            EXPECT_EQ(restored.Get(), scene.Get());
            ASSERT_HRESULT_SUCCEEDED(device->GetDepthStencilSurface(&restored));
            EXPECT_EQ(restored.Get(), depth.Get());

            ASSERT_HRESULT_SUCCEEDED(device->GetRenderTargetData(scene.Get(), readback.Get()));
            D3DLOCKED_RECT locked{};
            ASSERT_HRESULT_SUCCEEDED(readback->LockRect(&locked, nullptr, D3DLOCK_READONLY));
            const auto* row =
                    reinterpret_cast<const DWORD*>(static_cast<const char*>(locked.pBits) + 32 * locked.Pitch);
            if (!style || !draws_inside(*style))
                EXPECT_EQ(row[40], background);
            if (!style || style == GlowStyle::NEON)
                EXPECT_NE(row[28], background);
            if (!style)
                EXPECT_EQ(row[28] & 0xff00ffff, background & 0xff00ffff);
            if (style == GlowStyle::X_RAY)
                EXPECT_NE(row[40], background);
            ASSERT_HRESULT_SUCCEEDED(readback->UnlockRect());
        };
        draw(std::nullopt);
        for (auto style : all_styles)
        {
            SCOPED_TRACE(std::string(name(style)));
            draw(style);
        }
    }
#endif

#if defined(OMATH_GLOW_D3D10) || defined(OMATH_GLOW_D3D11)
    template<bool Is11, class Backend, class Target, class Device, class Context>
    void draw_on_warp(Device* device, Context* context)
    {
        using Texture = std::conditional_t<Is11, ID3D11Texture2D, ID3D10Texture2D>;
        using View = std::conditional_t<Is11, ID3D11ShaderResourceView, ID3D10ShaderResourceView>;
        using Color = std::conditional_t<Is11, ID3D11RenderTargetView, ID3D10RenderTargetView>;
        Backend backend(*context);
        const Extent extent{32, 32};
        const ClassicGlow glow{{255, 0, 0}, 1.f};
        std::array<UINT, 32 * 32> pixels{};
        for (int y = 12; y < 20; ++y)
            std::fill_n(pixels.begin() + y * 32 + 12, 8, 0xffffffff);
        std::conditional_t<Is11, D3D11_SUBRESOURCE_DATA, D3D10_SUBRESOURCE_DATA> data{pixels.data(), 128, 0};
        std::conditional_t<Is11, D3D11_TEXTURE2D_DESC, D3D10_TEXTURE2D_DESC> desc{};
        desc.Width = desc.Height = 32;
        desc.ArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        desc.BindFlags = Is11 ? UINT(D3D11_BIND_SHADER_RESOURCE) : UINT(D3D10_BIND_SHADER_RESOURCE);
        ComPtr<Texture> input, scene, readback;
        ComPtr<View> mask;
        ComPtr<Color> color;
        ASSERT_HRESULT_SUCCEEDED(device->CreateTexture2D(&desc, &data, &input));
        ASSERT_HRESULT_SUCCEEDED(device->CreateShaderResourceView(input.Get(), nullptr, &mask));
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        desc.BindFlags = Is11 ? UINT(D3D11_BIND_RENDER_TARGET) : UINT(D3D10_BIND_RENDER_TARGET);
        ASSERT_HRESULT_SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &scene));
        ASSERT_HRESULT_SUCCEEDED(device->CreateRenderTargetView(scene.Get(), nullptr, &color));
        auto staging = desc;
        staging.BindFlags = 0;
        if constexpr (Is11)
        {
            staging.Usage = D3D11_USAGE_STAGING;
            staging.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        }
        else
        {
            staging.Usage = D3D10_USAGE_STAGING;
            staging.CPUAccessFlags = D3D10_CPU_ACCESS_READ;
        }
        ASSERT_HRESULT_SUCCEEDED(device->CreateTexture2D(&staging, nullptr, &readback));
        const auto pixel = [&](int x) -> UINT
        {
            context->CopyResource(readback.Get(), scene.Get());
            std::conditional_t<Is11, D3D11_MAPPED_SUBRESOURCE, D3D10_MAPPED_TEXTURE2D> mapped{};
            if constexpr (Is11)
                EXPECT_HRESULT_SUCCEEDED(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &mapped));
            else
                EXPECT_HRESULT_SUCCEEDED(readback->Map(0, D3D10_MAP_READ, 0, &mapped));
            if (!mapped.pData)
                return 0;
            const auto value =
                    reinterpret_cast<const UINT*>(static_cast<const char*>(mapped.pData) + 16 * mapped.RowPitch)[x];
            if constexpr (Is11)
                context->Unmap(readback.Get(), 0);
            else
                readback->Unmap(0);
            return value;
        };
        const float clear[]{0, 0, 0, 127.f / 255.f};
        context->ClearRenderTargetView(color.Get(), clear);
        glow.render(backend, mask.Get(), Target{color.Get()}, extent);
        const auto halo = pixel(10);
        EXPECT_GT(halo & 255, 0u);
        EXPECT_EQ(halo & 0xffffff00, 0x7f000000u);
        desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        ASSERT_HRESULT_SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &scene));
        ASSERT_HRESULT_SUCCEEDED(device->CreateRenderTargetView(scene.Get(), nullptr, &color));
        EXPECT_THROW(glow.render(backend, mask.Get(), Target{color.Get()}, extent), std::invalid_argument);
        for (auto style : all_styles)
        {
            SCOPED_TRACE(std::string(name(style)));
            context->ClearRenderTargetView(color.Get(), clear);
            StyledGlow{style, glow}.render(backend, mask.Get(), Target{color.Get()}, extent, 1250ms);
            if (style == GlowStyle::NEON)
                EXPECT_GT(pixel(10) & 255, halo & 255);
            if (style == GlowStyle::X_RAY)
                EXPECT_GT(pixel(16) & 255, 0u);
        }
    }
#endif

#ifdef OMATH_GLOW_D3D10
    TEST(Glow, Direct3D10Warp)
    {
        ComPtr<ID3D10Device> device;
        ASSERT_HRESULT_SUCCEEDED(
                D3D10CreateDevice(nullptr, D3D10_DRIVER_TYPE_WARP, nullptr, 0, D3D10_SDK_VERSION, &device));
        draw_on_warp<false, d3d10::D3d10, d3d10::Target>(device.Get(), device.Get());
    }
#endif

#ifdef OMATH_GLOW_D3D11
    TEST(Glow, Direct3D11Warp)
    {
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext> context;
        ASSERT_HRESULT_SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
                                                   D3D11_SDK_VERSION, &device, nullptr, &context));
        draw_on_warp<true, d3d11::D3d11, d3d11::Target>(device.Get(), context.Get());
    }
#endif
} // namespace
#endif
