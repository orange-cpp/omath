# Silhouette glow

`omath::glow` ports the Classic effect and all 37 styles from tinyglow. Your renderer supplies a silhouette mask and a scene target. The backend runs two blurs and blends the effect into the scene.

## Interactive preview

Run `example_glow` to inspect Classic and all 37 styles on a trefoil knot, torus or star. The preview needs desktop OpenGL 4.3. On Windows, use an x64 Visual Studio developer shell with `VCPKG_ROOT` set.

```sh
cmake --preset windows-release-vcpkg -DOMATH_GLOW_OPENGL=ON
cmake --build cmake-build/build/windows-release-vcpkg --target example_glow
./out/Release/example_glow.exe
```

For other desktop builds, enable `OMATH_BUILD_EXAMPLES`, `OMATH_IMGUI_INTEGRATION` and `OMATH_GLOW_OPENGL`. Use the left and right arrows to switch styles. Space pauses both the animation and automatic rotation. Drag to rotate and scroll to zoom. Toggle **Enabled** to compare the same view without glow.

## Build

The portable pass data and embedded shaders are available through `<omath/glow/glow.hpp>` and `<omath/glow/shaders.hpp>`. Link `omath::omath` and enable the backends you use. Each option defaults to off.

| CMake option | Header under `omath/glow/` | Backend in `omath::glow` | Constructor input |
| --- | --- | --- | --- |
| `OMATH_GLOW_D3D9` | `d3d9.hpp` | `d3d9::D3d9` | `IDirect3DDevice9&` |
| `OMATH_GLOW_D3D10` | `d3d10.hpp` | `d3d10::D3d10` | `ID3D10Device&` |
| `OMATH_GLOW_D3D11` | `d3d11.hpp` | `d3d11::D3d11` | `ID3D11DeviceContext&` |
| `OMATH_GLOW_D3D12` | `d3d12.hpp` | `d3d12::D3d12` | `ID3D12Device&`, sRGB color format, optional stencil format |
| `OMATH_GLOW_OPENGL` | `opengl.hpp` | `opengl::OpenGl` | Current desktop OpenGL 4.3 context |

Direct3D uses the Windows SDK and D3DCompiler. OpenGL uses GLEW and OpenGL, available with the `glow-opengl` vcpkg feature. For Xmake use `glow_d3d9`, `glow_d3d10`, `glow_d3d11`, `glow_d3d12` or `glow_opengl`.

## Render a frame

Create the backend once per device or context. Reuse it across frames to cache the scratch textures and compiled styles. For example, with Direct3D 11 and an existing context, mask SRV and scene views, use the following setup and draw calls.

```cpp
#include <omath/glow/d3d11.hpp>

using namespace omath::glow;

d3d11::D3d11 backend{*context};
ClassicGlow glow{{80, 170, 255}, 5.f, 1.f, Quality::HALF};
StyledGlow neon{GlowStyle::NEON, glow};
const auto start = std::chrono::steady_clock::now();

// Each frame, skip zero-sized windows.
const Extent output{width, height};
const Extent mask_size = glow.mask_extent(output);
// Clear the mask to black and draw white silhouettes at mask_size.
if (use_neon)
{
    const auto elapsed = std::chrono::steady_clock::now() - start;
    neon.render(backend, mask_srv, d3d11::Target{unorm_rtv, stencil_dsv}, output, elapsed);
}
else
{
    glow.render(backend, mask_srv, d3d11::Target{srgb_rtv, stencil_dsv}, output);
}
```

Use a single-sample, linear RGBA8 mask with coverage in red. Keep the scene separate from the mask. Recreate the mask when its dimensions change. Half quality divides each dimension by two, rounds down and keeps at least one pixel per axis.

A supplied scene stencil admits nonzero pixels. Leave it out to allow the halo over the silhouette. Rim Light, Comic, Energy Shield, X-Ray and Burn always draw inside. Iterate `all_styles` and call `name(style)` and `draws_inside(style)` to build a selector.

Fire, Colored Flame and Ghost Fire follow nearby silhouette coverage. Use the same elapsed time when comparing a moving mask across frames to freeze the animation. Nearby silhouettes can influence each other's flames when they share a mask.

Classic uses an 8-bit sRGB color, thickness from 0 to 100 and intensity from 0.1 to 3. Styled effects add speed from 0.1 to 4 and size from 0.25 to 4. The pass builders clamp the controls. Invalid dimensions and unsupported target formats throw `std::invalid_argument`. Native failures throw `std::system_error` or `std::runtime_error`.

## Backend details

- **Direct3D 9** requires hardware vertex processing and Shader Model 3. Create a mask with `backend.create_mask(mask_size)` and pass its `.Get()` pointer. Supply color and optional depth-stencil surfaces in `d3d9::Target`. Render inside `BeginScene` and `EndScene`. The backend restores device state. Release the mask and call `release_scratch()` before a device reset.
- **Direct3D 10 and 11** take a mask SRV and a target with an RTV and optional DSV. Use an sRGB RTV for Classic and the corresponding UNORM RTV for styles. Direct3D 11 requires feature level 10.0 or higher.
- **Direct3D 12** takes a reusable `backend.create_mask(*texture)` and `d3d12::Target{list, rtv, dsv}`. Use one mip and one sample. Transition the mask to pixel shader resource, scene to render target and optional stencil to a compatible depth-stencil state. The backend records the scratch transitions. Submit the direct command list and retain the backend, mask and scene resources until the fence completes. Use the configured sRGB RTV format for Classic and its UNORM counterpart for styles.
- **OpenGL** takes a texture name and `opengl::Target{framebuffer, use_stencil}`. Use zero for the default framebuffer. Classic requires an sRGB-capable output. Styles use display-encoded blending. Keep the same context current through backend destruction.

Rebind the renderer's pipeline after Direct3D 10–12 or OpenGL draws, including descriptor heaps on Direct3D 12.

## Custom renderers

Implement `draw(mask, target, const ClassicPasses&)` and `draw(mask, target, const StyledPasses&)`, or accept `const DrawPasses&` for both. The `render` methods forward the backend's return value. Use `shaders::classic(api)` and `shaders::styled(api, style)` for shader source, profile and entry point.

Upload all four blur constants unchanged. For the fire styles, `vertical[3]` tells the vertical blur shader to store silhouette information in the green and blue channels alongside red coverage.

Run both blur passes into separate linear RGBA8 targets with clamped bilinear sampling. Classic samples the vertical result as sRGB. Styled composites sample linear blur at slot 0 and the mask at slot 1. Upload one or four composite vectors at `b0`, Direct3D 9 registers starting at `c0`, or OpenGL's `parameters` uniform. Blend with additive `ONE` and `ONE_MINUS_SRC_ALPHA`, disabling depth writes and tests. On OpenGL, render styles to an output-sized RGBA32F texture without blending or stencil, then use `shaders::opengl_style_resolve()` with the output height in `parameters.x` for the final scene blend.
