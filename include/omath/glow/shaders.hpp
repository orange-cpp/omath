#pragma once

#include "omath/glow/glow.hpp"
#include <string>
#include <utility>

namespace omath::glow::shaders
{
    enum class Api
    {
        OPENGL,
        DIRECT3D9,
        DIRECT3D10,
        DIRECT3D11,
        DIRECT3D12
    };

    struct Shader
    {
        std::string source;
        const char* entry;
        const char* profile;
    };

    struct ShaderSet
    {
        Shader fullscreen_vertex;
        Shader blur_fragment;
        Shader composite_fragment;
    };

    [[nodiscard]] ShaderSet classic(Api api);
    [[nodiscard]] ShaderSet styled(Api api, GlowStyle style);
    [[nodiscard]] Shader d3d9_style(GlowStyle style);
    [[nodiscard]] std::pair<Shader, Shader> opengl_style_resolve();
} // namespace omath::glow::shaders
