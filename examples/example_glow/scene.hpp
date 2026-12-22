#pragma once

#include <GL/glew.h>
#include <omath/glow/opengl.hpp>
#include <stdexcept>

namespace preview
{
    struct Settings
    {
        omath::glow::ClassicGlow glow{{62, 213, 255}, 3.5f, 1.f, omath::glow::Quality::HALF};
        int index = 1;
        int shape = 0;
        float speed = 1.f;
        float size = 1.f;
        float spin = 0.f;
        float tilt = .25f;
        float zoom = 1.f;
        float background[3]{.04f, .05f, .08f};
        bool enabled = true;
        bool stencil = true;
        bool rotate = true;
        bool paused = false;
    };

    // Sweep a tube along a periodic curve. Both the mask and scene use exactly the same geometry.
    constexpr auto vertex_source = R"glsl(#version 430 core
layout(location=0) uniform vec2 scale;
layout(location=1) uniform vec2 rotation;
layout(location=2) uniform int shape;
out vec3 normal;

vec3 curve(float t)
{
    if (shape == 1)
        return vec3(2.15 * cos(t), 2.15 * sin(t), 0);
    if (shape == 2)
        return vec3(cos(t), sin(t), 0) * (2.05 + 0.43 * cos(5*t));
    return vec3(sin(t) + 2*sin(2*t), cos(t) - 2*cos(2*t), -sin(3*t));
}

mat2 rotate(float a)
{
    return mat2(cos(a), sin(a), -sin(a), cos(a));
}

void main()
{
    const float tau = 6.28318530718;
    float t = tau * float(gl_InstanceID + gl_VertexID % 2) / 256.0;
    float a = tau * float(gl_VertexID / 2) / 48.0;
    vec3 tangent = normalize(curve(t + 0.001) - curve(t - 0.001));
    vec3 side = normalize(cross(tangent, vec3(0,0,1)));
    normal = cos(a)*side + sin(a)*cross(tangent, side);
    vec3 p = curve(t) + normal * (shape == 1 ? 0.85 : 0.50);
    p.yz = rotate(rotation.y)*p.yz;
    normal.yz = rotate(rotation.y)*normal.yz;
    p.xy = rotate(rotation.x)*p.xy;
    normal.xy = rotate(rotation.x)*normal.xy;
    gl_Position = vec4(p.xy * scale, -p.z * 0.20, 1.0);
}
)glsl";

    constexpr auto fragment_source = R"glsl(#version 430 core
layout(location=3) uniform bool mask;
in vec3 normal;
out vec4 color;
void main()
{
    if (mask) { color = vec4(1); return; }
    vec3 n = normalize(normal);
    float diffuse = max(dot(n, normalize(vec3(-0.5, 0.8, 0.4))), 0.0);
    float rim = pow(1.0 - abs(n.z), 3.0);
    vec3 r = reflect(vec3(0,0,-1), n);
    float strip = exp(-90.0 * pow(abs(r.y + 0.25*r.x - 0.55), 2.0));
    vec3 graphite = mix(vec3(0.055,0.065,0.10), vec3(0.31,0.35,0.44), diffuse);
    color = vec4(graphite + vec3(0.60,0.72,0.88) * (0.48 * strip + 0.6 * rim), 1.0);
}
)glsl";

    class Scene
    {
        omath::glow::opengl::OpenGl m_backend;
        GLuint m_program = glCreateProgram();
        GLuint m_vao{}, m_fbo{}, m_texture{};
        std::optional<omath::glow::Extent> m_size;

        void attach(GLenum stage, const char* source) const
        {
            const auto shader = glCreateShader(stage);
            glShaderSource(shader, 1, &source, nullptr);
            glCompileShader(shader);
            GLint compiled{};
            glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
            if (!compiled)
            {
                char log[2048]{};
                glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
                glDeleteShader(shader);
                throw std::runtime_error(log);
            }
            glAttachShader(m_program, shader);
            glDeleteShader(shader);
        }

        void prepare_mask(omath::glow::Extent size)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, m_fbo);
            if (m_size == size)
                return;
            glBindTexture(GL_TEXTURE_2D, m_texture);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.width(), size.height(), 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         nullptr);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
            glBindTexture(GL_TEXTURE_2D, 0);
            if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                throw std::runtime_error("Cannot create the silhouette framebuffer");
            m_size = size;
        }

    public:
        Scene()
        {
            attach(GL_VERTEX_SHADER, vertex_source);
            attach(GL_FRAGMENT_SHADER, fragment_source);
            glLinkProgram(m_program);
            GLint linked{};
            glGetProgramiv(m_program, GL_LINK_STATUS, &linked);
            if (!linked)
            {
                char log[2048]{};
                glGetProgramInfoLog(m_program, sizeof(log), nullptr, log);
                throw std::runtime_error(log);
            }
            glGenVertexArrays(1, &m_vao);
            glGenFramebuffers(1, &m_fbo);
            glGenTextures(1, &m_texture);
        }

        ~Scene()
        {
            glDeleteTextures(1, &m_texture);
            glDeleteFramebuffers(1, &m_fbo);
            glDeleteVertexArrays(1, &m_vao);
            glDeleteProgram(m_program);
        }

        void draw(omath::glow::Extent output, const Settings& settings, float canvas_fraction, double seconds)
        {
            using namespace omath::glow;
            const auto mask = settings.glow.mask_extent(output);
            const float width = output.width() * canvas_fraction;
            const float height = static_cast<float>(output.height());
            const float scale = std::min(width, height) * 0.205f * settings.zoom;
            glDisable(GL_FRAMEBUFFER_SRGB);
            glDisable(GL_BLEND);
            glDisable(GL_DEPTH_TEST);
            glDisable(GL_STENCIL_TEST);
            glUseProgram(m_program);
            glBindVertexArray(m_vao);
            glUniform2f(0, scale / width, scale / height);
            glUniform2f(1, settings.spin, settings.tilt);
            glUniform1i(2, settings.shape);

            if (settings.enabled)
            {
                prepare_mask(mask);
                glViewport(0, 0, static_cast<int>(mask.width() * canvas_fraction), mask.height());
                glClearColor(0, 0, 0, 0);
                glClear(GL_COLOR_BUFFER_BIT);
                glUniform1i(3, 1);
                glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 98, 256);
            }

            // Write zero in the model and one outside. Interior styles bypass this stencil.
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, static_cast<int>(width), output.height());
            glEnable(GL_DEPTH_TEST);
            glDepthMask(GL_TRUE);
            glEnable(GL_STENCIL_TEST);
            glStencilMask(0xff);
            glClearStencil(1);
            glClearColor(settings.background[0], settings.background[1], settings.background[2], 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
            glStencilFunc(GL_ALWAYS, 0, 0xff);
            glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
            glUniform1i(3, 0);
            glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 98, 256);

            const opengl::Target target{0, settings.stencil};
            if (settings.enabled && settings.index == 0)
                settings.glow.render(m_backend, m_texture, target, output);
            else if (settings.enabled)
            {
                const StyledGlow effect{all_styles[settings.index - 1], settings.glow, settings.speed, settings.size};
                effect.render(m_backend, m_texture, target, output, std::chrono::duration<double>(seconds));
            }
            glDisable(GL_FRAMEBUFFER_SRGB);
            glDisable(GL_STENCIL_TEST);
            glDisable(GL_DEPTH_TEST);
            glBindSampler(0, 0);
        }
    };
} // namespace preview
