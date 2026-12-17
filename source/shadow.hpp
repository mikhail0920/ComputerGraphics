#pragma once
#include "upload.hpp"

namespace application {

struct ShadowMap {
    static constexpr uint32_t size = 2048;
    static constexpr VkFormat format = VK_FORMAT_D32_SFLOAT;
    static constexpr VkImageSubresourceRange range{VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1};
    Texture depth;
    VkSampler sampler{};
    VkPipeline pipeline{};
    float bias = 1.5f;

    bool create() {
        VkFormatProperties props;
        vkGetPhysicalDeviceFormatProperties(context.physical_device, format, &props);
        constexpr auto required = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT |
                                  VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT;
        if ((props.optimalTilingFeatures & required) != required) return false;

        VkImageCreateInfo image{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        image.imageType = VK_IMAGE_TYPE_2D;
        image.format = format;
        image.extent = {size, size, 1};
        image.mipLevels = image.arrayLayers = 1;
        image.samples = VK_SAMPLE_COUNT_1_BIT;
        image.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VmaAllocationCreateInfo alloc{};
        alloc.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
        if (vmaCreateImage(context.allocator, &image, &alloc, &depth.image, &depth.memory, nullptr) != VK_SUCCESS)
            return false;

        VkImageViewCreateInfo view{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        view.image = depth.image;
        view.viewType = VK_IMAGE_VIEW_TYPE_2D;
        view.format = format;
        view.subresourceRange = range;
        if (vkCreateImageView(context.device, &view, nullptr, &depth.view) != VK_SUCCESS) return false;

        VkSamplerCreateInfo info{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
        info.minFilter = info.magFilter = VK_FILTER_NEAREST;
        info.addressModeU = info.addressModeV = info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        info.compareEnable = VK_TRUE;
        info.compareOp = VK_COMPARE_OP_LESS;
        return vkCreateSampler(context.device, &info, nullptr, &sampler) == VK_SUCCESS;
    }

    void transition(VkCommandBuffer cmd, bool writing) {
        constexpr auto tests = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT |
                               VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        constexpr auto frag = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        constexpr auto attachment = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.image = depth.image;
        barrier.subresourceRange = range;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        // The entire map is cleared each frame, so discard the previous contents.
        barrier.oldLayout = writing ? VK_IMAGE_LAYOUT_UNDEFINED : attachment;
        barrier.newLayout = writing ? attachment : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = writing ? 0 : VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        barrier.dstAccessMask = writing ? VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
                                          VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT
                                        : VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(cmd, writing ? frag : tests, writing ? tests : frag,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    void begin(VkCommandBuffer cmd) {
        transition(cmd, true);
        VkRenderingAttachmentInfo target{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
        target.imageView = depth.view;
        target.imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;
        target.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        target.clearValue.depthStencil = {1.0f, 0};
        target.storeOp = VK_ATTACHMENT_STORE_OP_STORE;

        VkRenderingInfo rendering{VK_STRUCTURE_TYPE_RENDERING_INFO};
        rendering.renderArea.extent = {size, size};
        rendering.layerCount = 1;
        rendering.pDepthAttachment = &target;
        vkCmdBeginRendering(cmd, &rendering);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
        VkViewport viewport{0, 0, float(size), float(size), 0, 1};
        vkCmdSetViewport(cmd, 0, 1, &viewport);
        vkCmdSetScissor(cmd, 0, 1, &rendering.renderArea);
        vkCmdSetDepthBias(cmd, bias, 0.0f, bias);
    }

    void end(VkCommandBuffer cmd) {
        vkCmdEndRendering(cmd);
        transition(cmd, false);
    }

    void destroy() {
        vkDestroyPipeline(context.device, pipeline, nullptr);
        vkDestroySampler(context.device, sampler, nullptr);
        depth.destroy();
    }
};

} // namespace application
