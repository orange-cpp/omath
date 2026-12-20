#pragma once

#ifdef OMATH_GLOW_D3D10
#include "omath/glow/glow.hpp"
#include <memory>

struct ID3D10Device;
struct ID3D10RenderTargetView;
struct ID3D10DepthStencilView;
struct ID3D10ShaderResourceView;

namespace omath::glow::d3d10
{
    struct Target
    {
        ID3D10RenderTargetView* color;
        ID3D10DepthStencilView* stencil = nullptr;
    };

    class D3d10
    {
    public:
        explicit D3d10(ID3D10Device& device);
        ~D3d10();

        /// Supply an sRGB RTV for Classic and an 8-bit UNORM RTV for styles. Rebind the pipeline after drawing.
        void draw(ID3D10ShaderResourceView* mask, Target target, const DrawPasses& passes);

    private:
        struct Pipeline;
        std::unique_ptr<Pipeline> m_pipeline;
    };
} // namespace omath::glow::d3d10
#endif
