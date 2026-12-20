#pragma once

#ifdef OMATH_GLOW_D3D9
#include "omath/glow/glow.hpp"
#include <d3d9.h>
#include <wrl/client.h>

namespace omath::glow::d3d9
{
    struct Target
    {
        IDirect3DSurface9* color;
        IDirect3DSurface9* stencil = nullptr;
    };

    class D3d9
    {
        template<class T>
        using ComPtr = Microsoft::WRL::ComPtr<T>;

    public:
        explicit D3d9(IDirect3DDevice9& device);
        [[nodiscard]] ComPtr<IDirect3DTexture9> create_mask(Extent extent) const;
        /// Release the caller's mask and these default-pool textures before Reset.
        void release_scratch() noexcept;
        /// Call between BeginScene and EndScene.
        void draw(IDirect3DTexture9* mask, Target target, const DrawPasses& passes);

    private:
        struct Texture
        {
            ComPtr<IDirect3DTexture9> texture;
            ComPtr<IDirect3DSurface9> surface;
        };

        [[nodiscard]] Texture scratch(Extent extent) const;
        [[nodiscard]] ComPtr<IDirect3DPixelShader9> pixel_shader(const DWORD* code) const;
        void configure_sampler(DWORD slot) const;
        void pass(IDirect3DTexture9* source, Target target, Extent extent, const float* constants, UINT count) const;

        ComPtr<IDirect3DDevice9> m_device;
        DWORD m_slots;
        ComPtr<IDirect3DVertexShader9> m_vertex;
        ComPtr<IDirect3DPixelShader9> m_blur, m_composite;
        std::array<ComPtr<IDirect3DPixelShader9>, all_styles.size()> m_styles;
        std::optional<Extent> m_extent;
        Texture m_horizontal, m_vertical;
    };
} // namespace omath::glow::d3d9
#endif
