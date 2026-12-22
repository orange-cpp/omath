#include "scene.hpp"
#include <GLFW/glfw3.h>
#include <cstdio>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

namespace preview
{
    using namespace omath::glow;
    constexpr float panel_width = 344.f;
    constexpr int style_count = static_cast<int>(all_styles.size()) + 1;
    constexpr ImVec4 accent{0.33f, 0.86f, 1.f, 1.f};

    const char* style_name(int index)
    {
        return index == 0 ? "Classic" : name(all_styles[index - 1]).data();
    }

    void theme()
    {
        ImGui::GetIO().IniFilename = nullptr;
        ImGui::GetIO().Fonts->AddFontDefaultVector();
        auto& style = ImGui::GetStyle();
        style.FontSizeBase = 16;
        style.WindowPadding = {24, 24};
        style.FramePadding = {10, 7};
        style.ItemSpacing = {10, 10};
        style.FrameRounding = style.GrabRounding = 5;
        style.GrabMinSize = 10;
        style.WindowBorderSize = 0;
        style.Colors[ImGuiCol_WindowBg] = {.075f, .088f, .125f, 1};
        style.Colors[ImGuiCol_FrameBg] = {.14f, .16f, .215f, 1};
        style.Colors[ImGuiCol_Button] = {.16f, .19f, .26f, 1};
        style.Colors[ImGuiCol_CheckMark] = style.Colors[ImGuiCol_SliderGrab] = accent;
        style.Colors[ImGuiCol_TextDisabled] = {.62f, .68f, .78f, 1};
    }

    void select_style(Settings& s)
    {
        if (ImGui::Button("<##prev") || ImGui::IsKeyPressed(ImGuiKey_LeftArrow))
            s.index = (s.index + style_count - 1) % style_count;
        ImGui::SameLine();
        ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x - 40);
        if (ImGui::BeginCombo("##style", style_name(s.index), ImGuiComboFlags_HeightLarge))
        {
            for (int i = 0; i < style_count; ++i)
            {
                if (ImGui::Selectable(style_name(i), i == s.index))
                    s.index = i;
                if (i == s.index)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button(">##next") || ImGui::IsKeyPressed(ImGuiKey_RightArrow))
            s.index = (s.index + 1) % style_count;
    }

    void controls(Settings& s, double& seconds)
    {
        const auto display = ImGui::GetIO().DisplaySize;
        ImGui::SetNextWindowPos({display.x - panel_width, 0});
        ImGui::SetNextWindowSize({panel_width, display.y});
        ImGui::Begin("Glow studio", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoScrollbar);
        ImGui::TextColored(accent, "OMATH   /   GLOW");
        ImGui::Spacing();
        ImGui::SeparatorText("Effect");
        select_style(s);
        ImGui::Checkbox("Enabled", &s.enabled);
        ImGui::SameLine(170);
        bool half = s.glow.quality == Quality::HALF;
        if (ImGui::Checkbox("Half res", &half))
            s.glow.quality = half ? Quality::HALF : Quality::FULL;
        ImGui::PushItemWidth(174);
        float rgb[]{s.glow.color[0] / 255.f, s.glow.color[1] / 255.f, s.glow.color[2] / 255.f};
        if (ImGui::ColorEdit3("Glow color", rgb, ImGuiColorEditFlags_DisplayHex))
        {
            for (int i = 0; i < 3; ++i)
                s.glow.color[i] = static_cast<std::uint8_t>(std::lround(255.f * std::clamp(rgb[i], 0.f, 1.f)));
        }
        ImGui::SliderFloat("Thickness", &s.glow.thickness, 0, 100, "%.2f", ImGuiSliderFlags_Logarithmic);
        ImGui::SliderFloat("Intensity", &s.glow.intensity, .1f, 3, "%.2f");
        ImGui::BeginDisabled(s.index == 0);
        ImGui::SliderFloat("Speed", &s.speed, .1f, 4, "%.2fx");
        ImGui::SliderFloat("Scale", &s.size, .25f, 4, "%.2fx");
        ImGui::EndDisabled();
        const bool inside = s.index != 0 && draws_inside(all_styles[s.index - 1]);
        ImGui::BeginDisabled(inside);
        ImGui::Checkbox("Exclude interior", &s.stencil);
        ImGui::EndDisabled();
        if (inside)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("Style override");
        }

        ImGui::Spacing();
        ImGui::SeparatorText("Scene");
        ImGui::Combo("Model", &s.shape, "Trefoil knot\0Torus\0Star\0");
        ImGui::ColorEdit3("Background", s.background, ImGuiColorEditFlags_DisplayHex);
        ImGui::Checkbox("Auto-rotate", &s.rotate);
        ImGui::PopItemWidth();
        ImGui::Spacing();
        if (ImGui::Button(s.paused ? "Resume" : "Pause", {140, 36}) || ImGui::IsKeyPressed(ImGuiKey_Space))
            s.paused = !s.paused;
        ImGui::SameLine();
        if (ImGui::Button("Reset", {140, 36}))
        {
            s = {};
            seconds = 0;
        }
        ImGui::End();
    }

    void canvas(Settings& s, double& seconds)
    {
        const auto& io = ImGui::GetIO();
        if (!s.paused)
        {
            seconds += io.DeltaTime;
            if (s.rotate)
                s.spin += io.DeltaTime * .28f;
        }
        if (!io.WantCaptureMouse && io.MousePos.x < io.DisplaySize.x - panel_width)
        {
            if (ImGui::IsMouseDragging(ImGuiMouseButton_Left))
            {
                s.spin += io.MouseDelta.x * .01f;
                s.tilt += io.MouseDelta.y * .01f;
            }
            s.zoom = std::clamp(s.zoom + io.MouseWheel * .1f, .3f, 2.f);
        }
        auto* list = ImGui::GetBackgroundDrawList();
        const auto text = ImGui::GetColorU32(ImGuiCol_Text);
        const auto muted = ImGui::GetColorU32(ImGuiCol_TextDisabled);
        list->AddText(nullptr, 32, {30, 26}, text, style_name(s.index));
        char label[80];
        std::snprintf(label, sizeof(label), "%02d / %02d    %s", s.index + 1, style_count,
                      !s.enabled ? "BYPASS"
                      : s.paused ? "PAUSED"
                                 : "LIVE");
        list->AddText({32, 68}, ImGui::GetColorU32(accent), label);
        list->AddText({30, io.DisplaySize.y - 42}, muted, "Drag: rotate   Wheel: zoom   Arrows: style   Space: pause");
    }

    void run(GLFWwindow* window)
    {
        Scene scene;
        Settings s;
        double seconds = 0;
        while (!glfwWindowShouldClose(window))
        {
            glfwPollEvents();
            int width, height;
            glfwGetFramebufferSize(window, &width, &height);
            if (width <= 0 || height <= 0)
            {
                glfwWaitEvents();
                continue;
            }
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            controls(s, seconds);
            canvas(s, seconds);
            ImGui::Render();

            const float fraction = 1.f - panel_width / ImGui::GetIO().DisplaySize.x;
            scene.draw({static_cast<unsigned>(width), static_cast<unsigned>(height)}, s, fraction, seconds);
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            glfwSwapBuffers(window);
        }
    }
} // namespace preview

int main()
{
    glfwSetErrorCallback(
            [](int, const char* message)
            {
                std::fprintf(stderr, "%s\n", message);
            });
    if (!glfwInit())
        return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SRGB_CAPABLE, GLFW_TRUE);
    glfwWindowHint(GLFW_STENCIL_BITS, 8);
    auto* window = glfwCreateWindow(1180, 760, "OMath | Glow studio", nullptr, nullptr);
    if (!window)
    {
        glfwTerminate();
        return 1;
    }
    glfwSetWindowSizeLimits(window, 940, 690, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    ImGui::CreateContext();
    preview::theme();
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 430 core");
    int result = 0;
    try
    {
        preview::run(window);
    }
    catch (const std::exception& error)
    {
        std::fprintf(stderr, "Glow preview failed: %s\n", error.what());
        result = 1;
    }
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return result;
}
