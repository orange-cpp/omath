#ifdef OMATH_GLOW_D3D12
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "omath/glow/d3d12.hpp"
#include "d3d_shader.hpp"

namespace omath::glow::d3d12
{
    using detail::check;
    using detail::compile;
    using detail::ComPtr;

    namespace
    {
        ComPtr<ID3D12RootSignature> root_signature(ID3D12Device& device)
        {
            D3D12_DESCRIPTOR_RANGE ranges[2]{};
            D3D12_ROOT_PARAMETER parameters[3]{};
            parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
            parameters[0].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            parameters[0].Constants.Num32BitValues = 16;
            for (UINT i = 0; i < 2; ++i)
            {
                ranges[i] = {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 1, i, 0, 0};
                parameters[i + 1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
                parameters[i + 1].ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
                parameters[i + 1].DescriptorTable = {1, &ranges[i]};
            }
            D3D12_STATIC_SAMPLER_DESC sampler{};
            sampler.Filter = D3D12_FILTER_MIN_MAG_LINEAR_MIP_POINT;
            sampler.AddressU = sampler.AddressV = sampler.AddressW = D3D12_TEXTURE_ADDRESS_MODE_CLAMP;
            sampler.MaxAnisotropy = 1;
            sampler.ComparisonFunc = D3D12_COMPARISON_FUNC_ALWAYS;
            sampler.ShaderVisibility = D3D12_SHADER_VISIBILITY_PIXEL;
            const D3D12_ROOT_SIGNATURE_DESC desc{3, parameters, 1, &sampler, D3D12_ROOT_SIGNATURE_FLAG_NONE};
            ComPtr<ID3DBlob> code, diagnostics;
            const auto result = D3D12SerializeRootSignature(&desc, D3D_ROOT_SIGNATURE_VERSION_1, &code, &diagnostics);
            check(result, diagnostics.Get());
            ComPtr<ID3D12RootSignature> root;
            check(device.CreateRootSignature(0, code->GetBufferPointer(), code->GetBufferSize(), IID_PPV_ARGS(&root)));
            return root;
        }

        void transition(ID3D12GraphicsCommandList& list, ID3D12Resource* resource, D3D12_RESOURCE_STATES before,
                        D3D12_RESOURCE_STATES after)
        {
            D3D12_RESOURCE_BARRIER barrier{};
            barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            barrier.Transition = {resource, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
            list.ResourceBarrier(1, &barrier);
        }

        void viewport(ID3D12GraphicsCommandList& list, Extent size)
        {
            const D3D12_VIEWPORT view{0, 0, static_cast<float>(size.width()), static_cast<float>(size.height()), 0, 1};
            const D3D12_RECT rect{0, 0, static_cast<LONG>(size.width()), static_cast<LONG>(size.height())};
            list.RSSetViewports(1, &view);
            list.RSSetScissorRects(1, &rect);
        }
    } // namespace

    D3d12::D3d12(ID3D12Device& device, DXGI_FORMAT srgb, DXGI_FORMAT stencil)
        : m_device(&device), m_linear(detail::linear_format(srgb)), m_stencil(stencil)
    {
        if (stencil != DXGI_FORMAT_UNKNOWN && stencil != DXGI_FORMAT_D24_UNORM_S8_UINT
            && stencil != DXGI_FORMAT_D32_FLOAT_S8X24_UINT)
            throw std::invalid_argument("Depth format has no stencil plane");

        m_root = root_signature(device);
        // D3DCompile produces SM5 bytecode for the native executor, as in tinyglow.
        auto sources = shaders::classic(shaders::Api::DIRECT3D11);
        const auto vertex = compile(sources.fullscreen_vertex);
        sources.fullscreen_vertex.entry = "fullscreen_quad";
        m_quad = compile(sources.fullscreen_vertex);
        const auto blur = compile(sources.blur_fragment);
        const auto composite = compile(sources.composite_fragment);
        m_blur = pipeline(vertex.Get(), blur.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, false);
        m_styled_blur = pipeline(m_quad.Get(), blur.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, false);
        m_composite = pipeline(vertex.Get(), composite.Get(), srgb, true);
        if (stencil != DXGI_FORMAT_UNKNOWN)
            m_stencil_composite = pipeline(vertex.Get(), composite.Get(), srgb, true, stencil);
    }

    ComPtr<ID3D12PipelineState> D3d12::pipeline(ID3DBlob* vertex, ID3DBlob* pixel, DXGI_FORMAT color, bool blend,
                                                DXGI_FORMAT stencil) const
    {
        D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
        desc.pRootSignature = m_root.Get();
        desc.VS = {vertex->GetBufferPointer(), vertex->GetBufferSize()};
        desc.PS = {pixel->GetBufferPointer(), pixel->GetBufferSize()};
        desc.BlendState.RenderTarget[0] = {blend,
                                           FALSE,
                                           D3D12_BLEND_ONE,
                                           D3D12_BLEND_INV_SRC_ALPHA,
                                           D3D12_BLEND_OP_ADD,
                                           D3D12_BLEND_ONE,
                                           D3D12_BLEND_INV_SRC_ALPHA,
                                           D3D12_BLEND_OP_ADD,
                                           D3D12_LOGIC_OP_NOOP,
                                           D3D12_COLOR_WRITE_ENABLE_ALL};
        desc.SampleMask = 0xffffffff;
        desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
        desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
        desc.RasterizerState.DepthClipEnable = TRUE;
        auto& depth = desc.DepthStencilState;
        depth.DepthFunc = D3D12_COMPARISON_FUNC_ALWAYS;
        depth.StencilEnable = stencil != DXGI_FORMAT_UNKNOWN;
        depth.StencilReadMask = 0xff;
        depth.FrontFace = {D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP, D3D12_STENCIL_OP_KEEP,
                           D3D12_COMPARISON_FUNC_NOT_EQUAL};
        depth.BackFace = depth.FrontFace;
        desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
        desc.NumRenderTargets = 1;
        desc.RTVFormats[0] = color;
        desc.DSVFormat = stencil;
        desc.SampleDesc.Count = 1;
        ComPtr<ID3D12PipelineState> state;
        check(m_device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&state)));
        return state;
    }

    Mask D3d12::create_mask(ID3D12Resource& source) const
    {
        const auto desc = source.GetDesc();
        ComPtr<ID3D12Device> device;
        check(source.GetDevice(IID_PPV_ARGS(&device)));
        if (device.Get() != m_device.Get() || desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D
            || desc.Width > LONG_MAX || desc.Height > LONG_MAX || desc.DepthOrArraySize != 1 || desc.MipLevels != 1
            || desc.SampleDesc.Count != 1 || (desc.Flags & D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE)
            || (desc.Format != DXGI_FORMAT_R8G8B8A8_UNORM && desc.Format != DXGI_FORMAT_R8G8B8A8_TYPELESS))
            throw std::invalid_argument("Glow requires a single-sample linear RGBA8 mask on the same device");

        Mask mask({static_cast<UINT>(desc.Width), desc.Height});
        mask.device = device;
        mask.source = &source;
        const D3D12_DESCRIPTOR_HEAP_DESC srv_heap{D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV, 4,
                                                  D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE, 0};
        const D3D12_DESCRIPTOR_HEAP_DESC rtv_heap{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 2, D3D12_DESCRIPTOR_HEAP_FLAG_NONE,
                                                  0};
        check(device->CreateDescriptorHeap(&srv_heap, IID_PPV_ARGS(&mask.shader_heap)));
        check(device->CreateDescriptorHeap(&rtv_heap, IID_PPV_ARGS(&mask.rtv_heap)));

        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        heap.CreationNodeMask = heap.VisibleNodeMask = 1;
        D3D12_RESOURCE_DESC scratch{};
        scratch.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        scratch.Width = desc.Width;
        scratch.Height = desc.Height;
        scratch.MipLevels = scratch.DepthOrArraySize = 1;
        scratch.SampleDesc.Count = 1;
        scratch.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
        scratch.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        D3D12_RENDER_TARGET_VIEW_DESC color{};
        color.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        color.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        auto rtv = mask.rtv_heap->GetCPUDescriptorHandleForHeapStart();
        for (std::size_t i = 0; i < mask.scratch.size(); ++i)
        {
            check(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &scratch,
                                                  D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr,
                                                  IID_PPV_ARGS(&mask.scratch[i])));
            mask.rtvs[i] = rtv;
            device->CreateRenderTargetView(mask.scratch[i].Get(), &color, rtv);
            rtv.ptr += device->GetDescriptorHandleIncrementSize(rtv_heap.Type);
        }

        const auto stride = device->GetDescriptorHandleIncrementSize(srv_heap.Type);
        auto cpu = mask.shader_heap->GetCPUDescriptorHandleForHeapStart();
        auto gpu = mask.shader_heap->GetGPUDescriptorHandleForHeapStart();
        ID3D12Resource* resources[]{&source, mask.scratch[0].Get(), mask.scratch[1].Get(), mask.scratch[1].Get()};
        for (std::size_t i = 0; i < mask.srvs.size(); ++i)
        {
            D3D12_SHADER_RESOURCE_VIEW_DESC view{};
            view.Format = i == 2 ? DXGI_FORMAT_R8G8B8A8_UNORM_SRGB : DXGI_FORMAT_R8G8B8A8_UNORM;
            view.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
            view.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
            view.Texture2D.MipLevels = 1;
            device->CreateShaderResourceView(resources[i], &view, cpu);
            mask.srvs[i] = gpu;
            cpu.ptr += stride;
            gpu.ptr += stride;
        }
        return mask;
    }

    void D3d12::validate_draw(const Mask& mask, const Target& target, const DrawPasses& p) const
    {
        if (!target.list || !target.color.ptr || mask.extent != p.mask_extent || mask.device.Get() != m_device.Get())
            throw std::invalid_argument("Invalid glow target, mask extent or device");
        if (p.output_extent.width() > LONG_MAX || p.output_extent.height() > LONG_MAX)
            throw std::invalid_argument("Glow output exceeds scissor range");
    }

    ID3D12PipelineState* D3d12::composite_pipeline(std::optional<GlowStyle> style, bool stencil)
    {
        if (stencil && m_stencil == DXGI_FORMAT_UNKNOWN)
            throw std::invalid_argument("No stencil format configured");
        if (!style)
            return stencil ? m_stencil_composite.Get() : m_composite.Get();

        auto& cached = m_styles.at(static_cast<std::size_t>(*style))[stencil];
        if (!cached)
        {
            const auto code = compile(shaders::styled(shaders::Api::DIRECT3D11, *style).composite_fragment);
            cached = pipeline(m_quad.Get(), code.Get(), m_linear, true, stencil ? m_stencil : DXGI_FORMAT_UNKNOWN);
        }
        return cached.Get();
    }

    void D3d12::draw(const Mask& mask, Target target, const DrawPasses& p)
    {
        validate_draw(mask, target, p);
        const bool stencil = target.stencil.ptr && p.uses_stencil();
        auto* composite = composite_pipeline(p.style, stencil);
        auto& list = *target.list;
        list.SetDescriptorHeaps(1, mask.shader_heap.GetAddressOf());
        list.SetGraphicsRootSignature(m_root.Get());
        list.SetGraphicsRootDescriptorTable(2, mask.srvs[0]);
        list.IASetPrimitiveTopology(p.style ? D3D_PRIMITIVE_TOPOLOGY_TRIANGLESTRIP
                                            : D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        list.SetPredication(nullptr, 0, D3D12_PREDICATION_OP_EQUAL_ZERO);
        list.OMSetStencilRef(0);
        list.SetPipelineState(p.style ? m_styled_blur.Get() : m_blur.Get());
        const UINT vertices = p.style ? 4 : 3;
        viewport(list, mask.extent);
        for (std::size_t i = 0; i < 2; ++i)
        {
            list.OMSetRenderTargets(1, &mask.rtvs[i], FALSE, nullptr);
            list.SetGraphicsRootDescriptorTable(1, mask.srvs[i]);
            list.SetGraphicsRoot32BitConstants(0, 4, i == 0 ? p.horizontal.data() : p.vertical.data(), 0);
            list.DrawInstanced(vertices, 1, 0, 0);
            transition(list, mask.scratch[i].Get(), D3D12_RESOURCE_STATE_RENDER_TARGET,
                       D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
        }

        viewport(list, p.output_extent);
        list.SetPipelineState(composite);
        list.OMSetRenderTargets(1, &target.color, FALSE, stencil ? &target.stencil : nullptr);
        list.SetGraphicsRootDescriptorTable(1, mask.srvs[p.style ? 3 : 2]);
        list.SetGraphicsRoot32BitConstants(0, p.style ? 16 : 4, p.composite.data(), 0);
        list.DrawInstanced(vertices, 1, 0, 0);
        for (const auto& texture : mask.scratch)
            transition(list, texture.Get(), D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE,
                       D3D12_RESOURCE_STATE_RENDER_TARGET);
    }
} // namespace omath::glow::d3d12
#endif
