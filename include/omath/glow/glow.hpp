#pragma once

#include "omath/utility/color.hpp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace omath::glow
{
    class Extent
    {
    public:
        constexpr Extent(std::uint32_t width, std::uint32_t height): m_width(width), m_height(height)
        {
            if (!width || !height)
                throw std::invalid_argument("Glow dimensions must be nonzero");
        }

        [[nodiscard]] constexpr std::uint32_t width() const noexcept
        {
            return m_width;
        }
        [[nodiscard]] constexpr std::uint32_t height() const noexcept
        {
            return m_height;
        }
        constexpr bool operator==(const Extent&) const noexcept = default;

    private:
        std::uint32_t m_width, m_height;
    };

    enum class Quality
    {
        FULL,
        HALF
    };

    enum class GlowStyle
    {
        NEON,
        RAINBOW,
        RAINBOW_CONTOUR,
        PULSE_WAVE,
        FLICKER,
        SCANLINE,
        HOT_CORE,
        SHARP,
        ELECTRIC,
        PLASMA,
        FIRE,
        SHIMMER,
        BREATHE,
        STROBE,
        DOUBLE_OUTLINE,
        CHROMATIC,
        GLITCH,
        TOPOGRAPHIC,
        AURORA,
        COLORED_FLAME,
        GHOST_FIRE,
        STORM,
        HOLOGRAM,
        FROST,
        GLITTER,
        MATRIX,
        GOD_RAYS,
        TOXIC,
        SONAR,
        RIM_LIGHT,
        CRISP_OUTLINE,
        COMIC,
        SMOKE,
        ENERGY_SHIELD,
        X_RAY,
        NEON_TUBE,
        BURN
    };

    inline constexpr auto all_styles = []
    {
        std::array<GlowStyle, static_cast<std::size_t>(GlowStyle::BURN) + 1> styles{};
        for (std::size_t i = 0; i < styles.size(); ++i)
            styles[i] = static_cast<GlowStyle>(i);
        return styles;
    }();

    [[nodiscard]] constexpr std::string_view name(GlowStyle style)
    {
        constexpr std::array names{"Neon",          "Rainbow",  "Rainbow Contour", "Pulse Wave",    "Flicker",
                                   "Scanline",      "Hot Core", "Sharp",           "Electric",      "Plasma",
                                   "Fire",          "Shimmer",  "Breathe",         "Strobe",        "Double Outline",
                                   "Chromatic",     "Glitch",   "Topographic",     "Aurora",        "Colored Flame",
                                   "Ghost Fire",    "Storm",    "Hologram",        "Frost",         "Glitter",
                                   "Matrix",        "God Rays", "Toxic",           "Sonar",         "Rim Light",
                                   "Crisp Outline", "Comic",    "Smoke",           "Energy Shield", "X-Ray",
                                   "Neon Tube",     "Burn"};
        static_assert(names.size() == all_styles.size());
        return names.at(static_cast<std::size_t>(style));
    }

    [[nodiscard]] constexpr bool draws_inside(GlowStyle style) noexcept
    {
        return style == GlowStyle::RIM_LIGHT || style == GlowStyle::COMIC || style == GlowStyle::ENERGY_SHIELD
               || style == GlowStyle::X_RAY || style == GlowStyle::BURN;
    }

    using Parameters = std::array<float, 4>;
    using Constants = std::array<Parameters, 4>;

    struct ClassicPasses
    {
        Extent mask_extent;
        Extent output_extent;
        Parameters horizontal;
        Parameters vertical;
        Parameters composite;
    };

    struct StyledPasses
    {
        GlowStyle style;
        Extent mask_extent;
        Extent output_extent;
        Parameters horizontal;
        Parameters vertical;
        Constants composite;
    };

    struct ClassicGlow
    {
        /// 8-bit sRGB.
        std::array<std::uint8_t, 3> color{255, 255, 255};
        float thickness = 5.f;
        float intensity = 1.f;
        Quality quality = Quality::FULL;

        [[nodiscard]] constexpr Extent mask_extent(Extent output) const noexcept
        {
            if (quality == Quality::FULL)
                return output;
            return {(std::max)(1u, output.width() / 2), (std::max)(1u, output.height() / 2)};
        }

        [[nodiscard]] ClassicPasses passes(Extent output) const noexcept
        {
            const auto mask = mask_extent(output);
            // Both axes intentionally use width, matching tinyglow's blur kernel.
            const float step = 1.f / static_cast<float>(mask.width());
            const auto linear = [](std::uint8_t channel)
            {
                return std::pow(channel / 255.f, 2.2f);
            };
            return {mask,
                    output,
                    {step, 0, 1, 0},
                    {0, step, std::clamp(thickness, 0.f, 100.f), 0},
                    {linear(color[0]), linear(color[1]), linear(color[2]), std::clamp(intensity, 0.1f, 3.f)}};
        }

        template<class Backend, class Mask, class Target>
        decltype(auto) render(Backend& backend, const Mask& mask, const Target& target, Extent output) const
        {
            return backend.draw(mask, target, passes(output));
        }
    };

    struct StyledGlow
    {
        GlowStyle style;
        ClassicGlow glow{};
        float speed = 1.f;
        float size = 1.f;

        [[nodiscard]] constexpr Extent mask_extent(Extent output) const noexcept
        {
            return glow.mask_extent(output);
        }

        [[nodiscard]] StyledPasses passes(Extent output, std::chrono::duration<double> elapsed) const noexcept
        {
            auto blur = glow.passes(output);
            // Fire uses the vertical pass's spare channels to locate the silhouette.
            if (style == GlowStyle::FIRE || style == GlowStyle::COLORED_FLAME || style == GlowStyle::GHOST_FIRE)
                blur.vertical[3] = 1.f;
            const auto extent = blur.mask_extent;
            const double seconds = std::fmod(elapsed.count(), 3600.0) * std::clamp(speed, 0.1f, 4.f);
            const float time = static_cast<float>(std::fmod(seconds, 3600.0));
            const auto [r, g, b] = glow.color;
            const auto color = Color::from_rgba(r, g, b, 255);
            const auto [h, s, v] = color.to_hsv();
            return {style,
                    extent,
                    output,
                    blur.horizontal,
                    blur.vertical,
                    {{{color.value().x, color.value().y, color.value().z, 1},
                      {time, 1.f / static_cast<float>(extent.width()), 1.f / static_cast<float>(extent.height()), 0},
                      {blur.composite[3], std::clamp(size, 0.25f, 4.f), 0, 0},
                      {h, s, v, 0}}}};
        }

        template<class Backend, class Mask, class Target>
        decltype(auto) render(Backend& backend, const Mask& mask, const Target& target, Extent output,
                              std::chrono::duration<double> elapsed) const
        {
            return backend.draw(mask, target, passes(output, elapsed));
        }
    };

    /// Common native backend layout. Classic uses only the first composite vector.
    struct DrawPasses
    {
        std::optional<GlowStyle> style;
        Extent mask_extent;
        Extent output_extent;
        Parameters horizontal;
        Parameters vertical;
        Constants composite;

        DrawPasses(const ClassicPasses& p) noexcept
            : mask_extent(p.mask_extent), output_extent(p.output_extent), horizontal(p.horizontal),
              vertical(p.vertical), composite{p.composite}
        {
        }
        DrawPasses(const StyledPasses& p) noexcept
            : style(p.style), mask_extent(p.mask_extent), output_extent(p.output_extent), horizontal(p.horizontal),
              vertical(p.vertical), composite(p.composite)
        {
        }

        [[nodiscard]] bool uses_stencil() const noexcept
        {
            return !style || !draws_inside(*style);
        }
    };
} // namespace omath::glow
