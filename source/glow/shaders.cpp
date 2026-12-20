#include "omath/glow/shaders.hpp"
#include "shader_sources.hpp"

namespace omath::glow::shaders
{
    ShaderSet classic(Api api)
    {
        if (api == Api::OPENGL)
            return {{source::fullscreen, "main", "430 core"},
                    {source::blur, "main", "430 core"},
                    {source::composite, "main", "430 core"}};

        if (api == Api::DIRECT3D9)
        {
            const std::string legacy = std::string("#define SHADER_MODEL_LEGACY 1\n") + source::classic;
            return {{legacy, "legacy_vertex", "vs_3_0"},
                    {legacy, "legacy_blur", "ps_3_0"},
                    {legacy, "legacy_composite", "ps_3_0"}};
        }

        const char* vs = api == Api::DIRECT3D10 ? "vs_4_0" : api == Api::DIRECT3D11 ? "vs_5_0" : "vs_6_0";
        const char* ps = api == Api::DIRECT3D10 ? "ps_4_0" : api == Api::DIRECT3D11 ? "ps_5_0" : "ps_6_0";
        return {{source::classic, "fullscreen_vertex", vs},
                {source::classic, "blur_fragment", ps},
                {source::classic, "composite_fragment", ps}};
    }

    ShaderSet styled(Api api, GlowStyle style)
    {
        auto result = classic(api);
        const char* header = source::modern;
        const char* entry = "float4 main(float4 position : SV_Position, float2 uv : TEXCOORD0) : SV_Target0 { return "
                            "composite_style(uv); }";
        if (api == Api::OPENGL)
        {
            result.fullscreen_vertex.source = source::fullscreen_quad;
            header = source::opengl;
            entry = "void main() { fragment = composite_style(uv); }";
        }
        else if (api == Api::DIRECT3D9)
        {
            header = source::d3d9;
            entry = "float4 main(float2 uv : TEXCOORD0) : COLOR { return composite_style(uv); }";
        }
        else
            result.fullscreen_vertex.entry = "fullscreen_quad";

        auto& fragment = result.composite_fragment;
        fragment.entry = "main";
        fragment.source = std::string(header) + '\n' + source::common + '\n'
                          + source::styles.at(static_cast<std::size_t>(style)) + '\n' + source::main + '\n' + entry;
        return result;
    }

    Shader d3d9_style(GlowStyle style)
    {
        return styled(Api::DIRECT3D9, style).composite_fragment;
    }

    std::pair<Shader, Shader> opengl_style_resolve()
    {
        return {{source::fullscreen, "main", "430 core"}, {source::style_resolve, "main", "430 core"}};
    }
} // namespace omath::glow::shaders
