#include "omath/glow/shaders.hpp"
#include <gtest/gtest.h>

namespace
{
    using namespace omath::glow;
    using namespace std::chrono_literals;

    TEST(Glow, ClassicReferenceConstants)
    {
        EXPECT_THROW(Extent(0, 1), std::invalid_argument);
        EXPECT_THROW(Extent(1, 0), std::invalid_argument);
        const ClassicGlow glow{{128, 255, 0}, 120.f, 0.f, Quality::HALF};
        const auto p = glow.passes({81, 25});
        EXPECT_EQ(p.mask_extent, Extent(40, 12));
        EXPECT_EQ(p.output_extent, Extent(81, 25));
        EXPECT_EQ(p.horizontal, (Parameters{1.f / 40, 0, 1, 0}));
        EXPECT_EQ(p.vertical, (Parameters{0, 1.f / 40, 100, 0}));
        EXPECT_NEAR(p.composite[0], 0.21951973f, 1e-6f);
        EXPECT_EQ(p.composite[1], 1);
        EXPECT_EQ(p.composite[2], 0);
        EXPECT_EQ(p.composite[3], 0.1f);
        EXPECT_EQ(glow.mask_extent({1, 1}), Extent(1, 1));
    }

    TEST(Glow, StyledConstantsAndAnimation)
    {
        const StyledGlow effect{GlowStyle::NEON, {{255, 0, 255}, -2, 5, Quality::HALF}, 5.f, 0.f};
        const auto p = effect.passes({81, 25}, 4501250ms);
        EXPECT_EQ(p.mask_extent, Extent(40, 12));
        EXPECT_EQ(p.vertical, (Parameters{0, 1.f / 40, 0, 0}));
        EXPECT_EQ(p.composite[0], (Parameters{1, 0, 1, 1}));
        EXPECT_EQ(p.composite[1], (Parameters{5, 1.f / 40, 1.f / 12, 0}));
        EXPECT_EQ(p.composite[2], (Parameters{3, 0.25f, 0, 0}));
        EXPECT_EQ(p.composite[3], (Parameters{5.f / 6, 1, 1, 0}));
        EXPECT_TRUE(DrawPasses(p).uses_stencil());
        EXPECT_FALSE(DrawPasses(StyledGlow{GlowStyle::X_RAY}.passes({1, 1}, 0s)).uses_stencil());
    }

    TEST(Glow, ShaderSets)
    {
        using namespace shaders;
        ASSERT_EQ(all_styles.size(), 37u);
        EXPECT_EQ(std::count_if(all_styles.begin(), all_styles.end(), draws_inside), 5);
        EXPECT_EQ(name(GlowStyle::X_RAY), "X-Ray");
        EXPECT_STREQ(classic(Api::DIRECT3D9).fullscreen_vertex.entry, "legacy_vertex");
        EXPECT_STREQ(classic(Api::DIRECT3D12).blur_fragment.profile, "ps_6_0");
        for (auto style : all_styles)
        {
            EXPECT_FALSE(name(style).empty());
            for (auto api : {Api::DIRECT3D9, Api::DIRECT3D10, Api::DIRECT3D11, Api::DIRECT3D12, Api::OPENGL})
            {
                const auto set = styled(api, style);
                EXPECT_NE(set.composite_fragment.source.find("float4 style("), std::string::npos);
                EXPECT_STREQ(set.composite_fragment.entry, "main");
            }
        }
    }
} // namespace
