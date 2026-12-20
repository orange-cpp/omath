#pragma once

#ifdef OMATH_GLOW_OPENGL
#include "omath/glow/glow.hpp"
#include <memory>

namespace omath::glow::opengl
{
    struct Target
    {
        unsigned framebuffer = 0;
        bool stencil = false;
    };

    /// Keep the same desktop OpenGL 4.3 context current during construction, rendering and destruction.
    class OpenGl
    {
    public:
        OpenGl();
        ~OpenGl();

        /// Pass a linear RGBA8 texture name. Rebind the renderer's pipeline after the composite.
        void draw(unsigned mask, Target target, const DrawPasses& passes);

    private:
        struct Pipeline;
        std::unique_ptr<Pipeline> m_pipeline;
    };
} // namespace omath::glow::opengl
#endif
