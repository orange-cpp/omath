#pragma once

#ifdef OMATH_GLOW_D3D11
#include "omath/glow/glow.hpp"
#include <memory>

struct ID3D11DeviceContext;
struct ID3D11RenderTargetView;
struct ID3D11DepthStencilView;
struct ID3D11ShaderResourceView;

namespace omath::glow::d3d11
{
    struct Target
    {
        ID3D11RenderTargetView* color;
        ID3D11DepthStencilView* stencil = nullptr;
    };

    class D3d11
    {
    public:
        explicit D3d11(ID3D11DeviceContext& context);
        ~D3d11();

        /// Supply an sRGB RTV for Classic and an 8-bit UNORM RTV for styles. Rebind the pipeline after drawing.
        void draw(ID3D11ShaderResourceView* mask, Target target, const DrawPasses& passes);

    private:
        struct Pipeline;
        std::unique_ptr<Pipeline> m_pipeline;
    };
} // namespace omath::glow::d3d11
#endif
