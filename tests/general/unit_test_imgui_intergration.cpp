//
// Created by Vlad on 10/23/2025.
//
#ifdef OMATH_IMGUI_INTEGRATION
#include <algorithm>
#include <omath/hud/renderer_realizations/imgui_renderer.hpp>
#include <omath/omath.hpp>
#include <gtest/gtest.h>

#define IMGUI_DEFINE_MATH_OPERATORS
#include <imgui.h>



using namespace omath;

TEST(unit_test_imgui_intergration, Vector2ToImVec2)
{
    constexpr Vector2 omath_vector_2d = {1.f, 2.f};
    constexpr ImVec2 imgui_vector_2d = {1, 2.f};

    constexpr auto converted = omath_vector_2d.to_im_vec2();
    EXPECT_NEAR(converted.x, imgui_vector_2d.x, 1.e-5f);
    EXPECT_NEAR(converted.y, imgui_vector_2d.y, 1.e-5f);
}

TEST(unit_test_imgui_intergration, Vector4ToImVec4)
{
    constexpr Vector4 omath_vector_2d = {1.f, 2.f, 3.f, 4.f};
    constexpr ImVec4 imgui_vector_4d = {1, 2.f, 3.f, 4.f};

    constexpr auto converted = omath_vector_2d.to_im_vec4();

    EXPECT_NEAR(converted.x, imgui_vector_4d.x, 1.e-5f);
    EXPECT_NEAR(converted.y, imgui_vector_4d.y, 1.e-5f);
    EXPECT_NEAR(converted.z, imgui_vector_4d.z, 1.e-5f);
    EXPECT_NEAR(converted.w, imgui_vector_4d.w, 1.e-5f);
}

TEST(unit_test_imgui_intergration, BarOutlineHasFourSolidCorners)
{
    auto* previous = ImGui::GetCurrentContext();
    auto* context = ImGui::CreateContext();
    ImGui::SetCurrentContext(context);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {32.f, 32.f};
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
    ImGui::NewFrame();

    hud::ImguiHudRenderer renderer;
    auto* list = ImGui::GetBackgroundDrawList();
    const Color outline{0.f, 0.f, 0.f, 0.5f};
    const ImU32 packed = outline.to_im_color();
    const auto white = ImGui::GetFontTexUvWhitePixel();
    for (const bool anti_alias : {false, true})
    {
        SCOPED_TRACE(anti_alias);
        if (anti_alias)
            list->Flags |= ImDrawListFlags_AntiAliasedLines;
        else
            list->Flags &= ~ImDrawListFlags_AntiAliasedLines;
        const auto flags = list->Flags;
        const auto start = list->VtxBuffer.Size;
        Vector2<float> min{2.25f, 2.25f};
        Vector2<float> max{6.75f, 12.75f};
        if (anti_alias)
            std::swap(min.y, max.y); // Dashed vertical bars supply the bottom edge first.
        renderer.add_rectangle(min, max, outline);
        EXPECT_EQ(list->Flags, flags);
        const auto corner_count = [&](float x, float y)
        {
            return std::count_if(list->VtxBuffer.begin() + start, list->VtxBuffer.end(),
                                 [&](const ImDrawVert& vertex)
                                 {
                                     return vertex.pos.x == x && vertex.pos.y == y && vertex.col == packed
                                            && vertex.uv.x == white.x && vertex.uv.y == white.y;
                                 });
        };
        EXPECT_EQ(corner_count(min.x, min.y), 1);
        EXPECT_EQ(corner_count(max.x, min.y), 1);
        EXPECT_EQ(corner_count(min.x, max.y), 1);
        EXPECT_EQ(corner_count(max.x, max.y), 1);
    }

    ImGui::EndFrame();
    ImGui::DestroyContext(context);
    ImGui::SetCurrentContext(previous);
}
#endif
