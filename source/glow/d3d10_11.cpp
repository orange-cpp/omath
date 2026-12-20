#if defined(OMATH_GLOW_D3D10) || defined(OMATH_GLOW_D3D11)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "d3d_shader.hpp"
#include "omath/glow/d3d10.hpp"
#include "omath/glow/d3d11.hpp"
#include <d3d10_1.h>
#include <d3d11.h>
#include <type_traits>

namespace omath::glow::detail
{
    template<bool Is11>
    struct ImmediatePipeline
    {
        template<class T10, class T11>
        using Native = std::conditional_t<Is11, T11, T10>;
        using Device = Native<ID3D10Device, ID3D11Device>;
        using VertexShader = Native<ID3D10VertexShader, ID3D11VertexShader>;
        using PixelShader = Native<ID3D10PixelShader, ID3D11PixelShader>;
        using Buffer = Native<ID3D10Buffer, ID3D11Buffer>;
        using SamplerState = Native<ID3D10SamplerState, ID3D11SamplerState>;
        using RasterizerState = Native<ID3D10RasterizerState, ID3D11RasterizerState>;
        using DepthStencilState = Native<ID3D10DepthStencilState, ID3D11DepthStencilState>;
        using BlendState = Native<ID3D10BlendState, ID3D11BlendState>;
        using ShaderResourceView = Native<ID3D10ShaderResourceView, ID3D11ShaderResourceView>;
        using RenderTargetView = Native<ID3D10RenderTargetView, ID3D11RenderTargetView>;
        using DepthStencilView = Native<ID3D10DepthStencilView, ID3D11DepthStencilView>;
        using Texture2D = Native<ID3D10Texture2D, ID3D11Texture2D>;
        using Context = Native<ID3D10Device, ID3D11DeviceContext>;
        using RenderDesc = Native<D3D10_RENDER_TARGET_VIEW_DESC, D3D11_RENDER_TARGET_VIEW_DESC>;

        struct Texture
        {
            ComPtr<RenderTargetView> color;
            ComPtr<ShaderResourceView> linear, srgb;
        };

        ComPtr<Device> device;
        ComPtr<Context> context;
        shaders::Api api = shaders::Api::DIRECT3D10;
        ComPtr<VertexShader> vertex, quad;
        ComPtr<PixelShader> blur, composite;
        std::array<ComPtr<PixelShader>, all_styles.size()> styles;
        ComPtr<Buffer> constants;
        ComPtr<SamplerState> sampler;
        ComPtr<RasterizerState> rasterizer;
        ComPtr<DepthStencilState> disabled, stencil_test;
        ComPtr<BlendState> blend;
        std::optional<Extent> extent;
        Texture horizontal, vertical;

        explicit ImmediatePipeline(Context& pipeline): context(&pipeline)
        {
            if constexpr (Is11)
            {
                context->GetDevice(&device);
                const auto level = device->GetFeatureLevel();
                if (level < D3D_FEATURE_LEVEL_10_0)
                    throw std::invalid_argument("Glow requires feature level 10.0 or higher");
                if (level >= D3D_FEATURE_LEVEL_11_0)
                    api = shaders::Api::DIRECT3D11;
            }
            else
                device = &pipeline;

            auto sources = shaders::classic(api);
            vertex = vertex_shader(sources.fullscreen_vertex);
            sources.fullscreen_vertex.entry = "fullscreen_quad";
            quad = vertex_shader(sources.fullscreen_vertex);
            blur = pixel_shader(sources.blur_fragment);
            composite = pixel_shader(sources.composite_fragment);

            Native<D3D10_BUFFER_DESC, D3D11_BUFFER_DESC> buffer{};
            buffer.ByteWidth = sizeof(Constants);
            buffer.BindFlags = Is11 ? UINT(D3D11_BIND_CONSTANT_BUFFER) : UINT(D3D10_BIND_CONSTANT_BUFFER);
            check(device->CreateBuffer(&buffer, nullptr, &constants));

            Native<D3D10_SAMPLER_DESC, D3D11_SAMPLER_DESC> filter{};
            filter.MaxAnisotropy = 1;
            Native<D3D10_RASTERIZER_DESC, D3D11_RASTERIZER_DESC> raster{};
            raster.DepthClipEnable = raster.MultisampleEnable = TRUE;
            Native<D3D10_DEPTH_STENCIL_DESC, D3D11_DEPTH_STENCIL_DESC> depth{};
            depth.StencilReadMask = 0xff;
            Native<D3D10_BLEND_DESC, D3D11_BLEND_DESC> blending{};
            if constexpr (Is11)
            {
                filter.Filter = D3D11_FILTER_MIN_MAG_LINEAR_MIP_POINT;
                filter.AddressU = filter.AddressV = filter.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
                filter.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
                raster.FillMode = D3D11_FILL_SOLID;
                raster.CullMode = D3D11_CULL_NONE;
                depth.DepthFunc = D3D11_COMPARISON_ALWAYS;
                depth.FrontFace = {D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP, D3D11_STENCIL_OP_KEEP,
                                   D3D11_COMPARISON_NOT_EQUAL};
                blending.RenderTarget[0] = {TRUE,
                                            D3D11_BLEND_ONE,
                                            D3D11_BLEND_INV_SRC_ALPHA,
                                            D3D11_BLEND_OP_ADD,
                                            D3D11_BLEND_ONE,
                                            D3D11_BLEND_INV_SRC_ALPHA,
                                            D3D11_BLEND_OP_ADD,
                                            D3D11_COLOR_WRITE_ENABLE_ALL};
            }
            else
            {
                filter.Filter = D3D10_FILTER_MIN_MAG_LINEAR_MIP_POINT;
                filter.AddressU = filter.AddressV = filter.AddressW = D3D10_TEXTURE_ADDRESS_CLAMP;
                filter.ComparisonFunc = D3D10_COMPARISON_ALWAYS;
                raster.FillMode = D3D10_FILL_SOLID;
                raster.CullMode = D3D10_CULL_NONE;
                depth.DepthFunc = D3D10_COMPARISON_ALWAYS;
                depth.FrontFace = {D3D10_STENCIL_OP_KEEP, D3D10_STENCIL_OP_KEEP, D3D10_STENCIL_OP_KEEP,
                                   D3D10_COMPARISON_NOT_EQUAL};
                blending.BlendEnable[0] = TRUE;
                blending.SrcBlend = blending.SrcBlendAlpha = D3D10_BLEND_ONE;
                blending.DestBlend = blending.DestBlendAlpha = D3D10_BLEND_INV_SRC_ALPHA;
                blending.BlendOp = blending.BlendOpAlpha = D3D10_BLEND_OP_ADD;
                blending.RenderTargetWriteMask[0] = D3D10_COLOR_WRITE_ENABLE_ALL;
            }
            depth.BackFace = depth.FrontFace;
            check(device->CreateSamplerState(&filter, &sampler));
            check(device->CreateRasterizerState(&raster, &rasterizer));
            check(device->CreateDepthStencilState(&depth, &disabled));
            depth.StencilEnable = TRUE;
            check(device->CreateDepthStencilState(&depth, &stencil_test));
            check(device->CreateBlendState(&blending, &blend));
        }

        ComPtr<VertexShader> vertex_shader(const shaders::Shader& shader) const
        {
            const auto code = compile(shader);
            ComPtr<VertexShader> result;
            if constexpr (Is11)
                check(device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &result));
            else
                check(device->CreateVertexShader(code->GetBufferPointer(), code->GetBufferSize(), &result));
            return result;
        }

        ComPtr<PixelShader> pixel_shader(const shaders::Shader& shader) const
        {
            const auto code = compile(shader);
            ComPtr<PixelShader> result;
            if constexpr (Is11)
                check(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), nullptr, &result));
            else
                check(device->CreatePixelShader(code->GetBufferPointer(), code->GetBufferSize(), &result));
            return result;
        }

        Texture texture(Extent size, bool srgb) const
        {
            Native<D3D10_TEXTURE2D_DESC, D3D11_TEXTURE2D_DESC> desc{};
            desc.Width = size.width();
            desc.Height = size.height();
            desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
            desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
            RenderDesc color{};
            color.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
            Native<D3D10_SHADER_RESOURCE_VIEW_DESC, D3D11_SHADER_RESOURCE_VIEW_DESC> sample{};
            sample.Format = color.Format;
            sample.ViewDimension = D3D_SRV_DIMENSION_TEXTURE2D;
            sample.Texture2D.MipLevels = 1;
            if constexpr (Is11)
            {
                desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
                color.ViewDimension = D3D11_RTV_DIMENSION_TEXTURE2D;
            }
            else
            {
                desc.BindFlags = D3D10_BIND_RENDER_TARGET | D3D10_BIND_SHADER_RESOURCE;
                color.ViewDimension = D3D10_RTV_DIMENSION_TEXTURE2D;
            }
            ComPtr<Texture2D> resource;
            Texture result;
            check(device->CreateTexture2D(&desc, nullptr, &resource));
            check(device->CreateRenderTargetView(resource.Get(), &color, &result.color));
            check(device->CreateShaderResourceView(resource.Get(), &sample, &result.linear));
            if (srgb)
            {
                sample.Format = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
                check(device->CreateShaderResourceView(resource.Get(), &sample, &result.srgb));
            }
            return result;
        }

        void set_pixel_shader(PixelShader* shader) const
        {
            if constexpr (Is11)
                context->PSSetShader(shader, nullptr, 0);
            else
                context->PSSetShader(shader);
        }

        void pass(ShaderResourceView* source, ShaderResourceView* mask, RenderTargetView* color,
                  DepthStencilView* stencil, Extent size, const Constants& data, UINT vertices) const
        {
            Native<D3D10_VIEWPORT, D3D11_VIEWPORT> viewport{};
            viewport.Width = static_cast<decltype(viewport.Width)>(size.width());
            viewport.Height = static_cast<decltype(viewport.Height)>(size.height());
            viewport.MaxDepth = 1;
            context->RSSetViewports(1, &viewport);
            ShaderResourceView* inputs[]{source, mask};
            context->OMSetRenderTargets(1, &color, stencil);
            context->PSSetShaderResources(0, 2, inputs);
            context->UpdateSubresource(constants.Get(), 0, nullptr, data.data(), 0, 0);
            context->Draw(vertices, 0);
            ShaderResourceView* empty[2]{};
            context->PSSetShaderResources(0, 2, empty);
        }

        PixelShader* composite_shader(DXGI_FORMAT format, std::optional<GlowStyle> style)
        {
            if (!style)
            {
                linear_format(format);
                return composite.Get();
            }

            if (format != DXGI_FORMAT_R8G8B8A8_UNORM && format != DXGI_FORMAT_B8G8R8A8_UNORM
                && format != DXGI_FORMAT_B8G8R8X8_UNORM)
                throw std::invalid_argument("Styled glow requires an 8-bit UNORM scene view");
            auto& cached = styles.at(static_cast<std::size_t>(*style));
            if (!cached)
                cached = pixel_shader(shaders::styled(api, *style).composite_fragment);
            return cached.Get();
        }

        void draw(ShaderResourceView* mask, RenderTargetView* color, DepthStencilView* stencil, const DrawPasses& p)
        {
            if (!mask || !color)
                throw std::invalid_argument("Glow requires mask and scene views");
            RenderDesc desc{};
            color->GetDesc(&desc);
            auto* shader = composite_shader(desc.Format, p.style);
            if (!p.uses_stencil())
                stencil = nullptr;
            if (extent != p.mask_extent)
            {
                auto first = texture(p.mask_extent, false);
                vertical = texture(p.mask_extent, true);
                horizontal = std::move(first);
                extent = p.mask_extent;
            }

            auto* vs = p.style ? quad.Get() : vertex.Get();
            const auto vertices = p.style ? 4u : 3u;
            context->IASetInputLayout(nullptr);
            context->IASetPrimitiveTopology(p.style ? D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP
                                                    : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
            context->SetPredication(nullptr, FALSE);
            context->SOSetTargets(0, nullptr, nullptr);
            if constexpr (Is11)
            {
                context->GSSetShader(nullptr, nullptr, 0);
                context->HSSetShader(nullptr, nullptr, 0);
                context->DSSetShader(nullptr, nullptr, 0);
                context->VSSetShader(vs, nullptr, 0);
            }
            else
            {
                context->GSSetShader(nullptr);
                context->VSSetShader(vs);
            }
            set_pixel_shader(blur.Get());
            context->PSSetSamplers(0, 1, sampler.GetAddressOf());
            context->PSSetConstantBuffers(0, 1, constants.GetAddressOf());
            context->RSSetState(rasterizer.Get());
            const float factors[4]{};
            context->OMSetBlendState(nullptr, factors, 0xffffffff);
            context->OMSetDepthStencilState(disabled.Get(), 0);
            pass(mask, nullptr, horizontal.color.Get(), nullptr, *extent, {p.horizontal}, vertices);
            pass(horizontal.linear.Get(), nullptr, vertical.color.Get(), nullptr, *extent, {p.vertical}, vertices);

            context->OMSetBlendState(blend.Get(), factors, 0xffffffff);
            if (stencil)
                context->OMSetDepthStencilState(stencil_test.Get(), 0);
            set_pixel_shader(shader);
            pass(p.style ? vertical.linear.Get() : vertical.srgb.Get(), p.style ? mask : nullptr, color, stencil,
                 p.output_extent, p.composite, vertices);
        }
    };
} // namespace omath::glow::detail

#ifdef OMATH_GLOW_D3D10
namespace omath::glow::d3d10
{
    struct D3d10::Pipeline : detail::ImmediatePipeline<false>
    {
        using ImmediatePipeline::ImmediatePipeline;
    };

    D3d10::D3d10(ID3D10Device& pipeline): m_pipeline(std::make_unique<Pipeline>(pipeline))
    {
    }
    D3d10::~D3d10() = default;

    void D3d10::draw(ID3D10ShaderResourceView* mask, Target target, const DrawPasses& passes)
    {
        m_pipeline->draw(mask, target.color, target.stencil, passes);
    }
} // namespace omath::glow::d3d10
#endif

#ifdef OMATH_GLOW_D3D11
namespace omath::glow::d3d11
{
    struct D3d11::Pipeline : detail::ImmediatePipeline<true>
    {
        using ImmediatePipeline::ImmediatePipeline;
    };

    D3d11::D3d11(ID3D11DeviceContext& pipeline): m_pipeline(std::make_unique<Pipeline>(pipeline))
    {
    }
    D3d11::~D3d11() = default;

    void D3d11::draw(ID3D11ShaderResourceView* mask, Target target, const DrawPasses& passes)
    {
        m_pipeline->draw(mask, target.color, target.stencil, passes);
    }
} // namespace omath::glow::d3d11
#endif
#endif
