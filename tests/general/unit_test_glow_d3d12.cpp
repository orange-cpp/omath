#ifdef OMATH_GLOW_D3D12
#include "omath/glow/d3d12.hpp"
#include <gtest/gtest.h>

namespace
{
    using Microsoft::WRL::ComPtr;
    using namespace omath::glow;
    using namespace std::chrono_literals;

    TEST(Glow, Direct3D12CommandList)
    {
        ComPtr<ID3D12Device> device;
        if (FAILED(D3D12CreateDevice(nullptr, D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))))
            GTEST_SKIP() << "No Direct3D 12 device";

        ComPtr<ID3D12CommandQueue> queue;
        ComPtr<ID3D12CommandAllocator> allocator;
        ComPtr<ID3D12GraphicsCommandList> list;
        ComPtr<ID3D12Fence> fence;
        const D3D12_COMMAND_QUEUE_DESC queue_desc{};
        ASSERT_HRESULT_SUCCEEDED(device->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(&queue)));
        ASSERT_HRESULT_SUCCEEDED(
                device->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_PPV_ARGS(&allocator)));
        ASSERT_HRESULT_SUCCEEDED(device->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, allocator.Get(), nullptr,
                                                           IID_PPV_ARGS(&list)));
        ASSERT_HRESULT_SUCCEEDED(device->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence)));

        constexpr Extent extent{32, 32};
        constexpr auto linear = DXGI_FORMAT_R8G8B8A8_UNORM;
        constexpr auto srgb = DXGI_FORMAT_R8G8B8A8_UNORM_SRGB;
        D3D12_HEAP_PROPERTIES heap{};
        heap.Type = D3D12_HEAP_TYPE_DEFAULT;
        heap.CreationNodeMask = heap.VisibleNodeMask = 1;
        D3D12_RESOURCE_DESC desc{};
        desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
        desc.Width = desc.Height = 32;
        desc.DepthOrArraySize = desc.MipLevels = desc.SampleDesc.Count = 1;
        desc.Format = DXGI_FORMAT_R8G8B8A8_TYPELESS;
        desc.Flags = D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET;
        ComPtr<ID3D12Resource> input, scene, readback;
        for (auto* texture : {input.GetAddressOf(), scene.GetAddressOf()})
            ASSERT_HRESULT_SUCCEEDED(device->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc,
                                                                     D3D12_RESOURCE_STATE_RENDER_TARGET, nullptr,
                                                                     IID_PPV_ARGS(texture)));

        constexpr UINT pitch = D3D12_TEXTURE_DATA_PITCH_ALIGNMENT;
        constexpr UINT image_size = pitch * 32;
        heap.Type = D3D12_HEAP_TYPE_READBACK;
        desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        desc.Width = image_size * 3;
        desc.Height = 1;
        desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        desc.Format = DXGI_FORMAT_UNKNOWN;
        desc.Flags = D3D12_RESOURCE_FLAG_NONE;
        ASSERT_HRESULT_SUCCEEDED(device->CreateCommittedResource(
                &heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_PPV_ARGS(&readback)));

        ComPtr<ID3D12DescriptorHeap> views;
        const D3D12_DESCRIPTOR_HEAP_DESC view_desc{D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 3};
        ASSERT_HRESULT_SUCCEEDED(device->CreateDescriptorHeap(&view_desc, IID_PPV_ARGS(&views)));
        auto mask_rtv = views->GetCPUDescriptorHandleForHeapStart();
        const auto stride = device->GetDescriptorHandleIncrementSize(view_desc.Type);
        const D3D12_CPU_DESCRIPTOR_HANDLE classic_rtv{mask_rtv.ptr + stride}, styled_rtv{mask_rtv.ptr + 2 * stride};
        D3D12_RENDER_TARGET_VIEW_DESC rtv{};
        rtv.ViewDimension = D3D12_RTV_DIMENSION_TEXTURE2D;
        rtv.Format = linear;
        device->CreateRenderTargetView(input.Get(), &rtv, mask_rtv);
        device->CreateRenderTargetView(scene.Get(), &rtv, styled_rtv);
        rtv.Format = srgb;
        device->CreateRenderTargetView(scene.Get(), &rtv, classic_rtv);

        const float black[]{0, 0, 0, 127.f / 255.f}, white[]{1, 1, 1, 1};
        const D3D12_RECT rect{12, 12, 20, 20};
        list->ClearRenderTargetView(mask_rtv, black, 0, nullptr);
        list->ClearRenderTargetView(mask_rtv, white, 1, &rect);
        D3D12_RESOURCE_BARRIER barrier{};
        barrier.Transition = {input.Get(), 0, D3D12_RESOURCE_STATE_RENDER_TARGET,
                              D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE};
        list->ResourceBarrier(1, &barrier);
        const auto capture = [&](UINT index)
        {
            barrier.Transition = {scene.Get(), 0, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE};
            list->ResourceBarrier(1, &barrier);
            D3D12_TEXTURE_COPY_LOCATION dst{}, src{};
            src.pResource = scene.Get();
            src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            dst.pResource = readback.Get();
            dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            dst.PlacedFootprint = {index * image_size, {linear, 32, 32, 1, pitch}};
            list->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
            std::swap(barrier.Transition.StateBefore, barrier.Transition.StateAfter);
            list->ResourceBarrier(1, &barrier);
        };

        d3d12::D3d12 backend(*device.Get(), srgb, DXGI_FORMAT_D24_UNORM_S8_UINT);
        const auto mask = backend.create_mask(*input.Get());
        const ClassicGlow glow{{255, 0, 0}, 1.f};
        list->ClearRenderTargetView(classic_rtv, black, 0, nullptr);
        glow.render(backend, mask, d3d12::Target{list.Get(), classic_rtv}, extent);
        capture(0);
        for (auto style : all_styles)
        {
            SCOPED_TRACE(std::string(name(style)));
            list->ClearRenderTargetView(styled_rtv, black, 0, nullptr);
            StyledGlow{style, glow}.render(backend, mask, d3d12::Target{list.Get(), styled_rtv}, extent, 1250ms);
            if (style == GlowStyle::NEON || style == GlowStyle::X_RAY)
                capture(style == GlowStyle::NEON ? 1 : 2);
        }
        ASSERT_HRESULT_SUCCEEDED(list->Close());
        ID3D12CommandList* commands[]{list.Get()};
        queue->ExecuteCommandLists(1, commands);
        ASSERT_HRESULT_SUCCEEDED(queue->Signal(fence.Get(), 1));
        ASSERT_HRESULT_SUCCEEDED(fence->SetEventOnCompletion(1, nullptr));
        ASSERT_HRESULT_SUCCEEDED(device->GetDeviceRemovedReason());
        void* data = nullptr;
        ASSERT_HRESULT_SUCCEEDED(readback->Map(0, nullptr, &data));
        const auto* row = static_cast<const unsigned char*>(data) + 16 * pitch;
        EXPECT_GT(row[10 * 4], 0);
        EXPECT_EQ(row[10 * 4 + 3], 127);
        EXPECT_GT(row[image_size + 10 * 4], row[10 * 4]);
        EXPECT_GT(row[2 * image_size + 16 * 4], 0);
        readback->Unmap(0, nullptr);
    }
} // namespace
#endif
