#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <d3dcompiler.h>
#include <omath/glow/d3d9.hpp>
#include <optional>
#include <string_view>
#include <system_error>
#include <utility>

namespace kf1_overlay
{
    using Microsoft::WRL::ComPtr;

    // One backend per device shares scratch textures and compiled styles across all three colours.
    struct GlowRenderer final
    {
        explicit GlowRenderer(IDirect3DDevice9& device): backend(device)
        {
            mask = pixel_shader(device, "float4 main() : COLOR { return 1; }");
            // KF1 modulates the scene after level rendering. Keep the effect in a transparent texture until
            // that draw has finished. Classic stores white coverage, styles already contain premultiplied RGBA.
            overlay = pixel_shader(device, R"hlsl(
sampler2D effect : register(s0);
sampler2D cutout : register(s1);
float4 tint : register(c0);

float4 main(float2 uv : TEXCOORD0) : COLOR
{
    float4 glow = tex2D(effect, uv);
    float4 classic = float4(tint.rgb * glow.r, glow.r);
    return lerp(glow, classic, tint.a) * (1.0 - tex2D(cutout, uv).r);
}
)hlsl");
            check(device.CreateStateBlock(D3DSBT_ALL, &state));
        }

        static void check(HRESULT result)
        {
            if (FAILED(result))
                throw std::system_error(result, std::system_category(), "KF1 glow");
        }

        omath::glow::d3d9::D3d9 backend;
        ComPtr<IDirect3DPixelShader9> mask, overlay;
        ComPtr<IDirect3DStateBlock9> state;

    private:
        static ComPtr<IDirect3DPixelShader9> pixel_shader(IDirect3DDevice9& device, std::string_view source)
        {
            ComPtr<ID3DBlob> code, diagnostics;
            const auto result = D3DCompile(source.data(), source.size(), nullptr, nullptr, nullptr, "main", "ps_3_0", 0,
                                           0, &code, &diagnostics);
            if (FAILED(result) && diagnostics)
                throw std::runtime_error(static_cast<const char*>(diagnostics->GetBufferPointer()));
            check(result);
            ComPtr<IDirect3DPixelShader9> shader;
            check(device.CreatePixelShader(static_cast<const DWORD*>(code->GetBufferPointer()), &shader));
            return shader;
        }
    };

    class ActorGlow final
    {
    public:
        void prepare(GlowRenderer& renderer, IDirect3DDevice9* device, omath::glow::Extent extent)
        {
            if (m_renderer == &renderer && m_extent == extent)
                return;

            release();
            m_mask = renderer.backend.create_mask(extent);
            GlowRenderer::check(m_mask->GetSurfaceLevel(0, &m_mask_surface));
            // Styles can change scene alpha, so the intermediate must have a real alpha channel.
            GlowRenderer::check(device->CreateTexture(extent.width(), extent.height(), 1, D3DUSAGE_RENDERTARGET,
                                                      D3DFMT_A8R8G8B8, D3DPOOL_DEFAULT, &m_effect, nullptr));
            GlowRenderer::check(m_effect->GetSurfaceLevel(0, &m_effect_surface));
            m_renderer = &renderer;
            m_extent = extent;
        }

        void release()
        {
            *this = {};
        }

        void discard()
        {
            m_mask_drawn = false;
            m_ready = false;
        }

        template<class DrawAgain>
        void draw_silhouette(IDirect3DDevice9* device, const DrawAgain& draw_again)
        {
            ComPtr<IDirect3DSurface9> game_target;
            if (!m_extent || FAILED(device->GetRenderTarget(0, &game_target)))
                return;

            D3DSURFACE_DESC description{};
            if (SUCCEEDED(game_target->GetDesc(&description)) && description.Width == m_extent->width()
                && description.Height == m_extent->height())
                redirect_draw(device, game_target.Get(), draw_again);
        }

        void render(IDirect3DDevice9* device, std::optional<omath::glow::GlowStyle> style, float thickness,
                    const std::array<float, 3>& color, std::chrono::duration<double> elapsed)
        {
            if (!m_mask_drawn || m_ready)
                return;

            const omath::glow::d3d9::Target target{m_effect_surface.Get()};
            GlowRenderer::check(device->ColorFill(target.color, nullptr, 0));
            omath::glow::ClassicGlow glow;
            glow.thickness = thickness;
            if (style)
            {
                for (std::size_t i = 0; i < color.size(); ++i)
                    glow.color[i] = static_cast<std::uint8_t>(std::lround(std::clamp(color[i], 0.f, 1.f) * 255.f));

                const omath::glow::StyledGlow styled{*style, glow};
                styled.render(m_renderer->backend, m_mask.Get(), target, *m_extent, elapsed);
                m_tint = {};
                // Only later foreground draws should cut holes in a style that paints the interior.
                if (omath::glow::draws_inside(*style))
                    GlowRenderer::check(device->ColorFill(m_mask_surface.Get(), nullptr, 0));
            }
            else
            {
                glow.render(m_renderer->backend, m_mask.Get(), target, *m_extent);
                m_tint = {color[0], color[1], color[2], 1.f};
            }
            m_ready = true;
        }

        template<class DrawAgain>
        void draw_cutout(IDirect3DDevice9* device, const DrawAgain& draw_again)
        {
            if (m_ready)
                draw_silhouette(device, draw_again);
        }

        bool lay(IDirect3DDevice9* device)
        {
            if (!m_ready)
                return false;

            discard();
            ComPtr<IDirect3DSurface9> game_depth;
            device->GetDepthStencilSurface(&game_depth);
            if (FAILED(m_renderer->state->Capture()))
                return false;

            const D3DVIEWPORT9 viewport{0, 0, m_extent->width(), m_extent->height(), 0.f, 1.f};
            device->SetViewport(&viewport);
            set_composite_states(device);
            set_blend_states(device);
            device->SetTexture(0, m_effect.Get());
            device->SetTexture(1, m_mask.Get());
            device->SetPixelShader(m_renderer->overlay.Get());
            device->SetPixelShaderConstantF(0, m_tint.data(), 1);

            // Pre-transformed vertices put the texels on D3D9 pixel centres.
            const float right = static_cast<float>(m_extent->width()) - .5f;
            const float bottom = static_cast<float>(m_extent->height()) - .5f;
            const float quad[][6] = {{-.5f, -.5f, 0, 1, 0, 0},
                                     {right, -.5f, 0, 1, 1, 0},
                                     {-.5f, bottom, 0, 1, 0, 1},
                                     {right, bottom, 0, 1, 1, 1}};
            const auto result = device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, quad, sizeof(quad[0]));
            device->SetDepthStencilSurface(game_depth.Get());
            m_renderer->state->Apply();
            return SUCCEEDED(result);
        }

    private:
        static constexpr std::array<std::pair<D3DRENDERSTATETYPE, DWORD>, 7> k_silhouette_states{
                {{D3DRS_ZENABLE, FALSE},
                 {D3DRS_STENCILENABLE, FALSE},
                 {D3DRS_ALPHABLENDENABLE, FALSE},
                 {D3DRS_ALPHATESTENABLE, FALSE},
                 {D3DRS_FOGENABLE, FALSE},
                 {D3DRS_SRGBWRITEENABLE, FALSE},
                 {D3DRS_COLORWRITEENABLE, 0xF}}};

        // The device is not a pure one, so what is changed here can be read back from it
        template<class DrawAgain>
        void redirect_draw(IDirect3DDevice9* device, IDirect3DSurface9* game_target, const DrawAgain& draw_again)
        {
            if (!m_mask_drawn && FAILED(device->ColorFill(m_mask_surface.Get(), nullptr, D3DCOLOR_XRGB(0, 0, 0))))
                return;

            m_mask_drawn = true;

            ComPtr<IDirect3DSurface9> game_depth;
            ComPtr<IDirect3DPixelShader9> game_shader;
            D3DVIEWPORT9 game_viewport{};
            std::array<DWORD, k_silhouette_states.size()> game_states{};

            device->GetDepthStencilSurface(&game_depth);
            device->GetPixelShader(&game_shader);
            device->GetViewport(&game_viewport);

            for (auto state = 0uz; state < k_silhouette_states.size(); ++state)
            {
                device->GetRenderState(k_silhouette_states[state].first, &game_states[state]);
                device->SetRenderState(k_silhouette_states[state].first, k_silhouette_states[state].second);
            }

            device->SetRenderTarget(0, m_mask_surface.Get());
            device->SetDepthStencilSurface(nullptr);
            device->SetViewport(&game_viewport);
            device->SetPixelShader(m_renderer->mask.Get());

            draw_again();

            device->SetPixelShader(game_shader.Get());
            device->SetRenderTarget(0, game_target);
            device->SetDepthStencilSurface(game_depth.Get());
            device->SetViewport(&game_viewport);

            for (auto state = 0uz; state < k_silhouette_states.size(); ++state)
                device->SetRenderState(k_silhouette_states[state].first, game_states[state]);
        }

        static void set_composite_states(IDirect3DDevice9* device)
        {
            device->SetRenderState(D3DRS_ZENABLE, FALSE);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
            device->SetRenderState(D3DRS_SCISSORTESTENABLE, FALSE);
            device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
            device->SetRenderState(D3DRS_FILLMODE, D3DFILL_SOLID);
            device->SetRenderState(D3DRS_COLORWRITEENABLE, 0xF);
            device->SetRenderState(D3DRS_SRGBWRITEENABLE, FALSE);
            device->SetRenderState(D3DRS_FOGENABLE, FALSE);
            device->SetRenderState(D3DRS_CLIPPING, TRUE);
            device->SetRenderState(D3DRS_STENCILENABLE, FALSE);
            device->SetRenderState(D3DRS_TWOSIDEDSTENCILMODE, FALSE);

            for (DWORD stage = 0; stage < 2; ++stage)
            {
                device->SetSamplerState(stage, D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
                device->SetSamplerState(stage, D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
                device->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
                device->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
                device->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_NONE);
                device->SetSamplerState(stage, D3DSAMP_SRGBTEXTURE, FALSE);
                device->SetTexture(stage, nullptr);
            }

            device->SetVertexShader(nullptr);
            device->SetFVF(D3DFVF_XYZRHW | D3DFVF_TEX1);
            device->SetDepthStencilSurface(nullptr);
        }

        // Premultiplied over the game's target, rgb + frame * (1 - a)
        static void set_blend_states(IDirect3DDevice9* device)
        {
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
            device->SetRenderState(D3DRS_BLENDOP, D3DBLENDOP_ADD);
            device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_ONE);
            device->SetRenderState(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
            device->SetRenderState(D3DRS_SEPARATEALPHABLENDENABLE, FALSE);
        }

        GlowRenderer* m_renderer{};
        std::optional<omath::glow::Extent> m_extent;
        ComPtr<IDirect3DTexture9> m_mask, m_effect;
        ComPtr<IDirect3DSurface9> m_mask_surface, m_effect_surface;
        omath::glow::Parameters m_tint{};
        bool m_mask_drawn = false;
        bool m_ready = false;
    };
} // namespace kf1_overlay
