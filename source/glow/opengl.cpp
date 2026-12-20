#ifdef OMATH_GLOW_OPENGL
#include "omath/glow/opengl.hpp"
#include "omath/glow/shaders.hpp"
#include <GL/glew.h>
#include <climits>

namespace omath::glow::opengl
{
    namespace
    {
        constexpr auto api = shaders::Api::OPENGL;

        struct Program
        {
            GLuint handle = 0;
            GLint parameters = -1;

            Program() = default;
            Program(const Program&) = delete;
            Program& operator=(const Program&) = delete;

            ~Program()
            {
                if (handle)
                    glDeleteProgram(handle);
            }

            void attach(GLenum stage, const char* text) const
            {
                const auto shader = glCreateShader(stage);
                if (!shader)
                    throw std::runtime_error("Cannot create glow shader");
                glShaderSource(shader, 1, &text, nullptr);
                glCompileShader(shader);
                GLint success = 0;
                glGetShaderiv(shader, GL_COMPILE_STATUS, &success);
                if (!success)
                {
                    char log[4096]{};
                    glGetShaderInfoLog(shader, sizeof(log), nullptr, log);
                    glDeleteShader(shader);
                    throw std::runtime_error(log);
                }
                glAttachShader(handle, shader);
                glDeleteShader(shader);
            }

            void link(const shaders::Shader& vertex, const shaders::Shader& fragment)
            {
                Program pending;
                pending.handle = glCreateProgram();
                if (!pending.handle)
                    throw std::runtime_error("Cannot create glow program");
                pending.attach(GL_VERTEX_SHADER, vertex.source.c_str());
                pending.attach(GL_FRAGMENT_SHADER, fragment.source.c_str());
                glLinkProgram(pending.handle);
                GLint success = 0;
                glGetProgramiv(pending.handle, GL_LINK_STATUS, &success);
                if (!success)
                {
                    char log[4096]{};
                    glGetProgramInfoLog(pending.handle, sizeof(log), nullptr, log);
                    throw std::runtime_error(log);
                }
                parameters = glGetUniformLocation(pending.handle, "parameters");
                if (parameters < 0)
                    throw std::runtime_error("Missing glow parameters uniform");
                std::swap(handle, pending.handle);
            }

            void draw(GLuint input, GLuint output, const float* data, GLsizei count = 1, bool quad = false) const
            {
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, output);
                glBindTexture(GL_TEXTURE_2D, input);
                glUseProgram(handle);
                glUniform4fv(parameters, count, data);
                glDrawArrays(quad ? GL_TRIANGLE_STRIP : GL_TRIANGLES, 0, quad ? 4 : 3);
            }
        };

        struct RenderTexture
        {
            GLuint texture = 0, framebuffer = 0;
            std::optional<Extent> extent;

            RenderTexture() = default;
            RenderTexture(const RenderTexture&) = delete;
            RenderTexture& operator=(const RenderTexture&) = delete;

            ~RenderTexture()
            {
                glDeleteFramebuffers(1, &framebuffer);
                glDeleteTextures(1, &texture);
            }

            void prepare(Extent size, GLenum format)
            {
                if (extent == size)
                    return;
                RenderTexture pending;
                glGenTextures(1, &pending.texture);
                glGenFramebuffers(1, &pending.framebuffer);
                if (!pending.texture || !pending.framebuffer)
                    throw std::runtime_error("Cannot allocate glow render texture");
                glBindTexture(GL_TEXTURE_2D, pending.texture);
                glTexStorage2D(GL_TEXTURE_2D, 1, format, static_cast<GLsizei>(size.width()),
                               static_cast<GLsizei>(size.height()));
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, pending.framebuffer);
                glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, pending.texture, 0);
                if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
                    throw std::runtime_error("Incomplete glow framebuffer");
                std::swap(texture, pending.texture);
                std::swap(framebuffer, pending.framebuffer);
                extent = size;
            }
        };

        bool fits_viewport(Extent size)
        {
            return size.width() <= INT_MAX && size.height() <= INT_MAX;
        }

        void viewport(Extent size)
        {
            glViewport(0, 0, static_cast<GLsizei>(size.width()), static_cast<GLsizei>(size.height()));
        }
    } // namespace

    struct OpenGl::Pipeline
    {
        GLuint vao = 0, sampler = 0;
        Program blur, styled_blur, composite, resolve;
        std::array<Program, all_styles.size()> styles;
        RenderTexture horizontal, linear, srgb, output;

        Program& composite_program(std::optional<GlowStyle> style)
        {
            if (!style)
                return composite;

            auto& program = styles.at(static_cast<std::size_t>(*style));
            if (!program.handle)
            {
                const auto sources = shaders::styled(api, *style);
                program.link(sources.fullscreen_vertex, sources.composite_fragment);
            }
            return program;
        }

        ~Pipeline()
        {
            glDeleteSamplers(1, &sampler);
            glDeleteVertexArrays(1, &vao);
        }
    };

    OpenGl::OpenGl()
    {
        if (glewInit() != GLEW_OK || !GLEW_VERSION_4_3)
            throw std::runtime_error("Glow requires a current desktop OpenGL 4.3 context");
        m_pipeline = std::make_unique<Pipeline>();
        auto& pipeline = *m_pipeline;
        const auto sources = shaders::classic(api);
        pipeline.blur.link(sources.fullscreen_vertex, sources.blur_fragment);
        pipeline.styled_blur.link(shaders::styled(api, GlowStyle::NEON).fullscreen_vertex, sources.blur_fragment);
        pipeline.composite.link(sources.fullscreen_vertex, sources.composite_fragment);
        const auto [vertex, fragment] = shaders::opengl_style_resolve();
        pipeline.resolve.link(vertex, fragment);
        glGenVertexArrays(1, &pipeline.vao);
        glGenSamplers(1, &pipeline.sampler);
        if (!pipeline.vao || !pipeline.sampler)
            throw std::runtime_error("Cannot create glow vertex array or sampler");
        glSamplerParameteri(pipeline.sampler, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(pipeline.sampler, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glSamplerParameteri(pipeline.sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glSamplerParameteri(pipeline.sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    }

    OpenGl::~OpenGl() = default;

    void OpenGl::draw(unsigned mask, Target target, const DrawPasses& p)
    {
        if (!mask || !fits_viewport(p.output_extent) || !fits_viewport(p.mask_extent))
            throw std::invalid_argument("Invalid glow mask or viewport size");
        auto& pipeline = *m_pipeline;
        const bool styled = p.style.has_value();
        auto& blur = styled ? pipeline.styled_blur : pipeline.blur;
        auto& vertical = styled ? pipeline.linear : pipeline.srgb;
        auto& composite = pipeline.composite_program(p.style);
        glActiveTexture(GL_TEXTURE0);
        pipeline.horizontal.prepare(p.mask_extent, GL_RGBA8);
        vertical.prepare(p.mask_extent, styled ? GL_RGBA8 : GL_SRGB8_ALPHA8);
        if (styled)
            pipeline.output.prepare(p.output_extent, GL_RGBA32F);

        glBindVertexArray(pipeline.vao);
        glBindSampler(0, pipeline.sampler);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        for (const GLenum state : {GL_DEPTH_TEST, GL_STENCIL_TEST, GL_SCISSOR_TEST, GL_CULL_FACE, GL_RASTERIZER_DISCARD,
                                   GL_SAMPLE_ALPHA_TO_COVERAGE, GL_SAMPLE_ALPHA_TO_ONE, GL_SAMPLE_COVERAGE,
                                   GL_SAMPLE_MASK, GL_COLOR_LOGIC_OP, GL_DITHER, GL_FRAMEBUFFER_SRGB, GL_BLEND})
            glDisable(state);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glDepthMask(GL_FALSE);
        viewport(p.mask_extent);
        blur.draw(mask, pipeline.horizontal.framebuffer, p.horizontal.data(), 1, styled);
        blur.draw(pipeline.horizontal.texture, vertical.framebuffer, p.vertical.data(), 1, styled);

        viewport(p.output_extent);
        if (styled)
        {
            // Shade in Direct3D raster order, then flip during the scene blend and stencil test.
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, mask);
            glBindSampler(1, pipeline.sampler);
            glActiveTexture(GL_TEXTURE0);
            composite.draw(vertical.texture, pipeline.output.framebuffer, p.composite[0].data(), 4, true);
            glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, 0);
            glBindSampler(1, 0);
            glActiveTexture(GL_TEXTURE0);
        }
        else
            glEnable(GL_FRAMEBUFFER_SRGB);

        glEnable(GL_BLEND);
        glBlendEquation(GL_FUNC_ADD);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        if (target.stencil && p.uses_stencil())
        {
            glEnable(GL_STENCIL_TEST);
            glStencilFunc(GL_NOTEQUAL, 0, 0xff);
            glStencilMask(0);
            glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
        }
        if (styled)
        {
            const Parameters height{static_cast<float>(p.output_extent.height()), 0, 0, 0};
            pipeline.resolve.draw(pipeline.output.texture, target.framebuffer, height.data());
        }
        else
            composite.draw(vertical.texture, target.framebuffer, p.composite[0].data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }
} // namespace omath::glow::opengl
#endif
