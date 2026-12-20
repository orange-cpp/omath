#ifdef OMATH_GLOW_D3D9
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "omath/glow/d3d9.hpp"
#include "d3d_shader.hpp"
#include <vector>

namespace omath::glow::d3d9
{
    using detail::check;
    using detail::compile;
    using detail::ComPtr;

    namespace
    {
        // State blocks exclude render targets and the depth surface.
        class SavedState
        {
            IDirect3DDevice9& m_device;
            ComPtr<IDirect3DStateBlock9> m_state;
            std::vector<ComPtr<IDirect3DSurface9>> m_targets;
            ComPtr<IDirect3DSurface9> m_depth;

        public:
            SavedState(IDirect3DDevice9& device, DWORD slots): m_device(device), m_targets(slots)
            {
                check(device.CreateStateBlock(D3DSBT_ALL, &m_state));
                for (DWORD i = 0; i < slots; ++i)
                {
                    const auto result = device.GetRenderTarget(i, &m_targets[i]);
                    if (!i || result != D3DERR_NOTFOUND)
                        check(result);
                }
                const auto result = device.GetDepthStencilSurface(&m_depth);
                if (result != D3DERR_NOTFOUND)
                    check(result);
            }

            HRESULT restore() noexcept
            {
                HRESULT result = S_OK;
                const auto record = [&](HRESULT hr)
                {
                    if (SUCCEEDED(result))
                        result = hr;
                };
                record(m_device.SetTexture(0, nullptr));
                record(m_device.SetTexture(1, nullptr));
                record(m_device.SetDepthStencilSurface(nullptr));
                for (DWORD i = 0; i < m_targets.size(); ++i)
                    record(m_device.SetRenderTarget(i, m_targets[i].Get()));
                record(m_device.SetDepthStencilSurface(m_depth.Get()));
                record(m_state->Apply());
                m_state.Reset();
                return result;
            }

            ~SavedState()
            {
                if (m_state)
                    restore();
            }
        };
    } // namespace

    D3d9::D3d9(IDirect3DDevice9& device): m_device(&device)
    {
        D3DCAPS9 caps{};
        check(device.GetDeviceCaps(&caps));
        m_slots = caps.NumSimultaneousRTs;
        const auto sources = shaders::classic(shaders::Api::DIRECT3D9);
        const auto vertex = compile(sources.fullscreen_vertex);
        check(device.CreateVertexShader(static_cast<const DWORD*>(vertex->GetBufferPointer()), &m_vertex));
        m_blur = pixel_shader(static_cast<const DWORD*>(compile(sources.blur_fragment)->GetBufferPointer()));
        m_composite = pixel_shader(static_cast<const DWORD*>(compile(sources.composite_fragment)->GetBufferPointer()));
    }

    ComPtr<IDirect3DPixelShader9> D3d9::pixel_shader(const DWORD* code) const
    {
        ComPtr<IDirect3DPixelShader9> shader;
        check(m_device->CreatePixelShader(code, &shader));
        return shader;
    }

    ComPtr<IDirect3DTexture9> D3d9::create_mask(Extent extent) const
    {
        ComPtr<IDirect3DTexture9> texture;
        const auto create = [&](D3DFORMAT format)
        {
            return m_device->CreateTexture(extent.width(), extent.height(), 1, D3DUSAGE_RENDERTARGET, format,
                                           D3DPOOL_DEFAULT, &texture, nullptr);
        };
        if (FAILED(create(D3DFMT_X8R8G8B8)))
            check(create(D3DFMT_A8R8G8B8));
        return texture;
    }

    D3d9::Texture D3d9::scratch(Extent extent) const
    {
        Texture result{create_mask(extent), {}};
        check(result.texture->GetSurfaceLevel(0, &result.surface));
        return result;
    }

    void D3d9::release_scratch() noexcept
    {
        m_extent.reset();
        m_horizontal = {};
        m_vertical = {};
    }

    void D3d9::configure_sampler(DWORD slot) const
    {
        const auto set = [&](D3DSAMPLERSTATETYPE state, DWORD value)
        {
            check(m_device->SetSamplerState(slot, state, value));
        };
        set(D3DSAMP_ADDRESSU, D3DTADDRESS_CLAMP);
        set(D3DSAMP_ADDRESSV, D3DTADDRESS_CLAMP);
        set(D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
        set(D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
        set(D3DSAMP_MIPFILTER, D3DTEXF_NONE);
        set(D3DSAMP_MAXMIPLEVEL, 0);
        set(D3DSAMP_SRGBTEXTURE, 0);
    }

    void D3d9::pass(IDirect3DTexture9* source, Target target, Extent extent, const float* constants, UINT count) const
    {
        const float x = 1.f / static_cast<float>(extent.width());
        const float y = 1.f / static_cast<float>(extent.height());
        // D3D9 half-pixel correction for an XYZ/UV strip.
        const float vertices[][5] = {
                {-1 - x, 1 + y, 0, 0, 0}, {1 - x, 1 + y, 0, 1, 0}, {-1 - x, -1 + y, 0, 0, 1}, {1 - x, -1 + y, 0, 1, 1}};
        check(m_device->SetTexture(0, nullptr));
        check(m_device->SetRenderTarget(0, target.color));
        check(m_device->SetDepthStencilSurface(target.stencil));
        check(m_device->SetTexture(0, source));
        check(m_device->SetPixelShaderConstantF(0, constants, count));
        check(m_device->DrawPrimitiveUP(D3DPT_TRIANGLESTRIP, 2, vertices, sizeof(vertices[0])));
    }

    void D3d9::draw(IDirect3DTexture9* mask, Target target, const DrawPasses& p)
    {
        if (!mask || !target.color)
            throw std::invalid_argument("Glow requires a mask and color surface");
        D3DSURFACE_DESC input{}, output{};
        check(mask->GetLevelDesc(0, &input));
        check(target.color->GetDesc(&output));
        if (Extent(input.Width, input.Height) != p.mask_extent
            || Extent(output.Width, output.Height) != p.output_extent)
            throw std::invalid_argument("Glow texture sizes do not match pass extents");

        auto* composite = m_composite.Get();
        if (p.style)
        {
            ComPtr<IDirect3DSurface9> surface;
            check(mask->GetSurfaceLevel(0, &surface));
            if (surface.Get() == target.color)
                throw std::invalid_argument("Styled glow requires distinct mask and scene surfaces");
            auto& shader = m_styles.at(static_cast<std::size_t>(*p.style));
            if (!shader)
            {
                const auto code = compile(shaders::d3d9_style(*p.style));
                shader = pixel_shader(static_cast<const DWORD*>(code->GetBufferPointer()));
            }
            composite = shader.Get();
        }
        if (m_extent != p.mask_extent)
        {
            release_scratch();
            m_horizontal = scratch(p.mask_extent);
            m_vertical = scratch(p.mask_extent);
            m_extent = p.mask_extent;
        }

        SavedState saved(*m_device.Get(), m_slots);
        for (DWORD i = 1; i < m_slots; ++i)
            check(m_device->SetRenderTarget(i, nullptr));
        check(m_device->SetDepthStencilSurface(nullptr));
        check(m_device->SetTexture(1, nullptr));
        check(m_device->SetVertexShader(m_vertex.Get()));
        check(m_device->SetFVF(D3DFVF_XYZ | D3DFVF_TEX1));
        check(m_device->SetStreamSourceFreq(0, 1));
        const auto set = [&](D3DRENDERSTATETYPE state, DWORD value)
        {
            check(m_device->SetRenderState(state, value));
        };
        for (const auto state : {D3DRS_ZENABLE, D3DRS_ZWRITEENABLE, D3DRS_ALPHATESTENABLE, D3DRS_SCISSORTESTENABLE,
                                 D3DRS_FOGENABLE, D3DRS_CLIPPLANEENABLE, D3DRS_ALPHABLENDENABLE, D3DRS_SRGBWRITEENABLE,
                                 D3DRS_STENCILENABLE, D3DRS_TWOSIDEDSTENCILMODE, D3DRS_SEPARATEALPHABLENDENABLE})
            set(state, 0);
        set(D3DRS_CULLMODE, D3DCULL_NONE);
        set(D3DRS_FILLMODE, D3DFILL_SOLID);
        set(D3DRS_COLORWRITEENABLE, 0xf);
        set(D3DRS_CLIPPING, 1);
        set(D3DRS_MULTISAMPLEMASK, 0xffffffff);
        configure_sampler(0);
        check(m_device->SetPixelShader(m_blur.Get()));
        pass(mask, {m_horizontal.surface.Get()}, p.mask_extent, p.horizontal.data(), 1);
        pass(m_horizontal.texture.Get(), {m_vertical.surface.Get()}, p.mask_extent, p.vertical.data(), 1);

        if (!p.uses_stencil())
            target.stencil = nullptr;
        set(D3DRS_ALPHABLENDENABLE, 1);
        set(D3DRS_BLENDOP, D3DBLENDOP_ADD);
        set(D3DRS_SRCBLEND, D3DBLEND_ONE);
        set(D3DRS_DESTBLEND, D3DBLEND_INVSRCALPHA);
        set(D3DRS_SRGBWRITEENABLE, !p.style);
        set(D3DRS_STENCILENABLE, target.stencil != nullptr);
        set(D3DRS_STENCILFUNC, D3DCMP_NOTEQUAL);
        set(D3DRS_STENCILREF, 0);
        set(D3DRS_STENCILMASK, 0xff);
        set(D3DRS_STENCILWRITEMASK, 0);
        set(D3DRS_STENCILPASS, D3DSTENCILOP_KEEP);
        set(D3DRS_STENCILFAIL, D3DSTENCILOP_KEEP);
        set(D3DRS_STENCILZFAIL, D3DSTENCILOP_KEEP);
        check(m_device->SetSamplerState(0, D3DSAMP_SRGBTEXTURE, !p.style));
        if (p.style)
        {
            configure_sampler(1);
            check(m_device->SetTexture(1, mask));
        }
        check(m_device->SetPixelShader(composite));
        pass(m_vertical.texture.Get(), target, p.output_extent, p.composite[0].data(), p.style ? 4 : 1);
        check(saved.restore());
    }
} // namespace omath::glow::d3d9
#endif
