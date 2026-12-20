#ifdef OMATH_TEST_GLOW_OPENGL
#include "omath/glow/opengl.hpp"
#include <GL/glew.h>
#include <GLFW/glfw3.h>
#include <gtest/gtest.h>

namespace
{
    using namespace omath::glow;
    using namespace std::chrono_literals;

    TEST(Glow, OpenGl43)
    {
        if (!glfwInit())
            GTEST_SKIP() << "No GLFW display";
        struct GlfwSession
        {
            ~GlfwSession()
            {
                glfwTerminate();
            }
        } session;
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
        glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
        glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
        const std::unique_ptr<GLFWwindow, decltype(&glfwDestroyWindow)> window(
                glfwCreateWindow(32, 32, "glow", nullptr, nullptr), glfwDestroyWindow);
        if (!window)
            GTEST_SKIP() << "No OpenGL 4.3 context";
        glfwMakeContextCurrent(window.get());
        opengl::OpenGl backend;
        GLuint textures[2]{}, fbo = 0;
        glGenTextures(2, textures);
        std::array<unsigned, 32 * 32> pixels{};
        for (int y = 12; y < 20; y++)
            std::fill_n(pixels.begin() + y * 32 + 12, 8, 0xffffffff);
        glBindTexture(GL_TEXTURE_2D, textures[0]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 32, 32, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindTexture(GL_TEXTURE_2D, textures[1]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, 32, 32, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, textures[1], 0);
        ASSERT_EQ(glCheckFramebufferStatus(GL_FRAMEBUFFER), GL_FRAMEBUFFER_COMPLETE);
        const opengl::Target target{fbo};
        const ClassicGlow glow{{255, 0, 0}, 1.f};
        glClearColor(0, 0, 0, 127.f / 255.f);
        glClear(GL_COLOR_BUFFER_BIT);
        glow.render(backend, textures[0], target, {32, 32});
        const auto sample = [](int x)
        {
            std::array<unsigned char, 4> pixel{};
            glReadPixels(x, 16, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
            EXPECT_EQ(glGetError(), GL_NO_ERROR);
            return pixel;
        };
        const auto classic = sample(10);
        EXPECT_GT(classic[0], 0);
        EXPECT_EQ(classic[3], 127);
        for (auto style : all_styles)
        {
            SCOPED_TRACE(std::string(name(style)));
            glClear(GL_COLOR_BUFFER_BIT);
            StyledGlow{style, glow}.render(backend, textures[0], target, {32, 32}, 1250ms);
            EXPECT_EQ(glGetError(), GL_NO_ERROR);
            if (style == GlowStyle::NEON)
                EXPECT_GT(sample(10)[0], classic[0]);
            if (style == GlowStyle::X_RAY)
                EXPECT_GT(sample(16)[0], 0);
        }
        glDeleteTextures(2, textures);
        glDeleteFramebuffers(1, &fbo);
    }
} // namespace
#endif
