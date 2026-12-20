#pragma once

#include "omath/glow/shaders.hpp"
#include <d3dcompiler.h>
#include <dxgiformat.h>
#include <system_error>
#include <wrl/client.h>

namespace omath::glow::detail
{
    using Microsoft::WRL::ComPtr;

    inline void check(HRESULT result, ID3DBlob* diagnostics = nullptr)
    {
        if (FAILED(result))
            throw std::system_error(result, std::system_category(),
                                    diagnostics ? static_cast<const char*>(diagnostics->GetBufferPointer())
                                                : "Direct3D glow");
    }

    inline ComPtr<ID3DBlob> compile(const shaders::Shader& shader)
    {
        ComPtr<ID3DBlob> code, diagnostics;
        const auto result = D3DCompile(shader.source.data(), shader.source.size(), nullptr, nullptr, nullptr,
                                       shader.entry, shader.profile, 0, 0, &code, &diagnostics);
        check(result, diagnostics.Get());
        return code;
    }

    inline DXGI_FORMAT linear_format(DXGI_FORMAT srgb)
    {
        switch (srgb)
        {
        case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB:
            return DXGI_FORMAT_R8G8B8A8_UNORM;
        case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB:
            return DXGI_FORMAT_B8G8R8A8_UNORM;
        case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
            return DXGI_FORMAT_B8G8R8X8_UNORM;
        default:
            throw std::invalid_argument("Classic glow requires an sRGB scene view");
        }
    }
} // namespace omath::glow::detail
