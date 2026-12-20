#pragma once

#ifdef OMATH_GLOW_D3D12
#include "omath/glow/glow.hpp"
#include <d3d12.h>
#include <wrl/client.h>

namespace omath::glow::d3d12
{
    struct Target
    {
        ID3D12GraphicsCommandList* list;
        D3D12_CPU_DESCRIPTOR_HANDLE color;
        D3D12_CPU_DESCRIPTOR_HANDLE stencil{};
    };

    class Mask
    {
        friend class D3d12;
        explicit Mask(Extent size): extent(size)
        {
        }

        Extent extent;
        Microsoft::WRL::ComPtr<ID3D12Device> device;
        Microsoft::WRL::ComPtr<ID3D12Resource> source;
        Microsoft::WRL::ComPtr<ID3D12DescriptorHeap> shader_heap, rtv_heap;
        std::array<Microsoft::WRL::ComPtr<ID3D12Resource>, 2> scratch;
        std::array<D3D12_GPU_DESCRIPTOR_HANDLE, 4> srvs{};
        std::array<D3D12_CPU_DESCRIPTOR_HANDLE, 2> rtvs{};
    };

    class D3d12
    {
        template<class T>
        using ComPtr = Microsoft::WRL::ComPtr<T>;

    public:
        D3d12(ID3D12Device& device, DXGI_FORMAT srgb, DXGI_FORMAT stencil = DXGI_FORMAT_UNKNOWN);
        [[nodiscard]] Mask create_mask(ID3D12Resource& source) const;

        /// The caller transitions the source, scene and stencil, submits the list, and keeps all resources
        /// (including this backend and mask) alive until GPU completion. Rebind descriptor heaps afterwards.
        void draw(const Mask& mask, Target target, const DrawPasses& passes);

    private:
        void validate_draw(const Mask& mask, const Target& target, const DrawPasses& passes) const;
        [[nodiscard]] ID3D12PipelineState* composite_pipeline(std::optional<GlowStyle> style, bool stencil);
        [[nodiscard]] ComPtr<ID3D12PipelineState> pipeline(ID3DBlob* vertex, ID3DBlob* pixel, DXGI_FORMAT color,
                                                           bool blend, DXGI_FORMAT stencil = DXGI_FORMAT_UNKNOWN) const;
        ComPtr<ID3D12Device> m_device;
        ComPtr<ID3D12RootSignature> m_root;
        ComPtr<ID3DBlob> m_quad;
        ComPtr<ID3D12PipelineState> m_blur, m_styled_blur, m_composite, m_stencil_composite;
        DXGI_FORMAT m_linear, m_stencil;
        std::array<std::array<ComPtr<ID3D12PipelineState>, 2>, all_styles.size()> m_styles;
    };
} // namespace omath::glow::d3d12
#endif
