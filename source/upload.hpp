#pragma once

#include "graphics_internal.hpp"
#include <cstdio>

#define STBI_ONLY_PNG
#define STB_IMAGE_IMPLEMENTATION
#include "third_party/stb_image.h"

namespace application {
using graphics::internal::context;

struct Buffer {
    VkBuffer handle{};
    VmaAllocation memory{};

    bool create(VkDeviceSize bytes, VkBufferUsageFlags usage, bool host = false) {
        VkBufferCreateInfo info{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        info.size = bytes;
        info.usage = usage;
        VmaAllocationCreateInfo alloc{};
        alloc.usage = VMA_MEMORY_USAGE_AUTO;
        if (host)
            alloc.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT;
        else
            alloc.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        return vmaCreateBuffer(context.allocator, &info, &alloc, &handle, &memory, nullptr) == VK_SUCCESS;
    }

    bool write(const void* data, VkDeviceSize size, VkDeviceSize offset = 0) {
        return vmaCopyMemoryToAllocation(context.allocator, data, memory, offset, size) == VK_SUCCESS;
    }

    void destroy() {
        if (handle) vmaDestroyBuffer(context.allocator, handle, memory);
        *this = {};
    }
};

// One-time transfers during initialization. Keep staging alive until the copy finishes.
struct Upload {
    Buffer staging;
    VkCommandPool pool{};
    VkCommandBuffer cmd{};

    ~Upload() {
        vkDestroyCommandPool(context.device, pool, nullptr);
        staging.destroy();
    }

    bool begin(const void* data, VkDeviceSize bytes) {
        if (!staging.create(bytes, VK_BUFFER_USAGE_TRANSFER_SRC_BIT, true) ||
            !staging.write(data, bytes)) return false;

        VkCommandPoolCreateInfo info{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
        info.queueFamilyIndex = context.graphics_queue_index;
        info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
        if (vkCreateCommandPool(context.device, &info, nullptr, &pool) != VK_SUCCESS) return false;

        VkCommandBufferAllocateInfo alloc{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
        alloc.commandPool = pool;
        alloc.commandBufferCount = 1;
        alloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        if (vkAllocateCommandBuffers(context.device, &alloc, &cmd) != VK_SUCCESS) return false;

        VkCommandBufferBeginInfo begin{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        return vkBeginCommandBuffer(cmd, &begin) == VK_SUCCESS;
    }

    bool finish() {
        if (vkEndCommandBuffer(cmd) != VK_SUCCESS) return false;
        VkSubmitInfo submit{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submit.commandBufferCount = 1;
        submit.pCommandBuffers = &cmd;
        return vkQueueSubmit(context.graphics_queue, 1, &submit, VK_NULL_HANDLE) == VK_SUCCESS &&
               vkQueueWaitIdle(context.graphics_queue) == VK_SUCCESS;
    }
};

bool upload_geometry(Buffer& dst, const void* data, VkDeviceSize bytes, VkBufferUsageFlags usage) {
    Upload upload;
    if (!dst.create(bytes, usage | VK_BUFFER_USAGE_TRANSFER_DST_BIT) ||
        !upload.begin(data, bytes)) return false;
    VkBufferCopy region{0, 0, bytes};
    vkCmdCopyBuffer(upload.cmd, upload.staging.handle, dst.handle, 1, &region);

    VkMemoryBarrier ready{VK_STRUCTURE_TYPE_MEMORY_BARRIER};
    ready.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    ready.dstAccessMask = VK_ACCESS_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_INDEX_READ_BIT;
    vkCmdPipelineBarrier(upload.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_VERTEX_INPUT_BIT,
                         0, 1, &ready, 0, nullptr, 0, nullptr);
    return upload.finish();
}

struct Texture {
    VkImage image{};
    VmaAllocation memory{};
    VkImageView view{};

    bool load(const char* path, VkFormat format = VK_FORMAT_R8G8B8A8_SRGB) {
        int w, h;
        auto pixels = stbi_load(path, &w, &h, nullptr, STBI_rgb_alpha);
        if (!pixels) {
            std::fprintf(stderr, "%s: %s\n", path, stbi_failure_reason());
            return false;
        }
        Upload upload;
        bool started = upload.begin(pixels, VkDeviceSize(w) * h * 4);
        stbi_image_free(pixels);
        if (!started) return false;

        VkImageCreateInfo info{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        info.imageType = VK_IMAGE_TYPE_2D;
        info.format = format;
        info.extent = {uint32_t(w), uint32_t(h), 1};
        info.mipLevels = info.arrayLayers = 1;
        info.samples = VK_SAMPLE_COUNT_1_BIT;
        info.tiling = VK_IMAGE_TILING_OPTIMAL;
        info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        VmaAllocationCreateInfo alloc{};
        alloc.usage = VMA_MEMORY_USAGE_AUTO;
        alloc.requiredFlags = VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT;
        if (vmaCreateImage(context.allocator, &info, &alloc, &image, &memory, nullptr) != VK_SUCCESS)
            return false;

        VkImageMemoryBarrier barrier{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
        barrier.image = image;
        barrier.srcQueueFamilyIndex = barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        barrier.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        barrier.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
        barrier.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        vkCmdPipelineBarrier(upload.cmd, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);

        VkBufferImageCopy copy{};
        copy.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        copy.imageExtent = info.extent;
        vkCmdCopyBufferToImage(upload.cmd, upload.staging.handle, image, barrier.newLayout, 1, &copy);

        barrier.oldLayout = barrier.newLayout;
        barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        barrier.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        vkCmdPipelineBarrier(upload.cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
                             0, 0, nullptr, 0, nullptr, 1, &barrier);
        if (!upload.finish()) return false;

        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = format;
        vi.subresourceRange = barrier.subresourceRange;
        return vkCreateImageView(context.device, &vi, nullptr, &view) == VK_SUCCESS;
    }

    void destroy() {
        vkDestroyImageView(context.device, view, nullptr);
        if (image) vmaDestroyImage(context.allocator, image, memory);
        *this = {};
    }
};
} // namespace application
