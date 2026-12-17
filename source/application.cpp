#include "application.hpp"
#include "dodecahedron.hpp"
#include "shadow.hpp"
#include <cstddef>

#include <imgui.h>

#include <cstdint>
#include <fstream>
#include <vector>
#include <algorithm>

namespace application {

VkShaderModule vertex_shader = VK_NULL_HANDLE;
VkShaderModule fragment_shader = VK_NULL_HANDLE;
VkPipelineLayout pipeline_layout = VK_NULL_HANDLE;
VkPipeline graphics_pipeline = VK_NULL_HANDLE;

struct alignas(16) FigureSettings {
    float rotation[4] = {0.35f, 0.55f, 0.0f, 0.0f};
    float position[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float scale[4] = {1.0f, 1.0f, 1.0f, 0.0f};

	float camera_position[4] = {0.0f, 3.0f, 7.0f, 0.0f};
    float camera_rotation[4] = {-0.41f, 0.0f, 0.0f, 0.0f};
    float camera_fov = 50.0f;

    int32_t perspective = 1;
};

FigureSettings figure_settings;

struct alignas(16) LightingSettings {
    float direction[4] = {0.65f, -1.0f, -0.4f, 0.0f};
    float color[4] = {1.0f, 1.0f, 1.0f, 0.8f};
    float ambient[4] = {1.0f, 1.0f, 1.0f, 0.12f};
    float specular[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    float material[4] = {32.0f, 0.5f, 0.0f, 0.0f};
    float shadow_width = 12.0f;
};

ShadowMap shadow;
LightingSettings lighting_settings;

Buffer vertex_buffer, index_buffer, lighting_buffer, model_buffer;
uint32_t model_stride{};
VkDescriptorSetLayout material_layout{};
VkDescriptorPool material_pool{};
VkSampler sampler{};
Texture enamel, brass, glow, wood, tiles, black;
VkDescriptorSet materials[3]{};

struct Effect {
    float time;
    int32_t enabled;
};
float elapsed;
bool animated[2]{};
int selected[2]{0, 1};
bool second_model = false;

bool read_spirv(const char* path, std::vector<uint32_t>& code){
	std::ifstream file(path, std::ios::binary | std::ios::ate);

	if (!file) return false;

	const std::streamsize byte_count = file.tellg();

	if (byte_count <= 0 || byte_count % sizeof(uint32_t) != 0) return false;

	code.resize(byte_count / sizeof(uint32_t));

	file.seekg(0, std::ios::beg);
	file.read(reinterpret_cast<char*>(code.data()), byte_count);

	return file.good();
}

bool create_shader_module(const std::vector<uint32_t>& code, VkShaderModule& module){
	VkShaderModuleCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = code.size() * sizeof(uint32_t);
	info.pCode = code.data();

	VkResult result = vkCreateShaderModule(graphics::internal::context.device, &info, nullptr, &module);

	return result == VK_SUCCESS;
}

bool create_resources() {
    Dodecahedron mesh;
    // A horizontal floor shares the buffers with the dodecahedron.
    std::vector<Vertex> vertices(mesh.vertices, mesh.vertices + 60);
    vertices.insert(vertices.end(), {
        {{-6, -1.85f, -6}, {0,1,0}, {0,0}},
        {{ 6, -1.85f, -6}, {0,1,0}, {3,0}},
        {{ 6, -1.85f,  6}, {0,1,0}, {3,3}},
        {{-6, -1.85f,  6}, {0,1,0}, {0,3}}
    });
    std::vector<uint16_t> indices(mesh.indices, mesh.indices + 108);
    indices.insert(indices.end(), {60,62,61, 60,63,62});
    if (!upload_geometry(vertex_buffer, vertices.data(), vertices.size()*sizeof(Vertex), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT) ||
        !upload_geometry(index_buffer, indices.data(), indices.size()*sizeof(uint16_t), VK_BUFFER_USAGE_INDEX_BUFFER_BIT) ||
        !shadow.create()) return false;

    VkPhysicalDeviceProperties props;
    vkGetPhysicalDeviceProperties(context.physical_device, &props);
    const auto alignment = props.limits.minUniformBufferOffsetAlignment;
    model_stride = (sizeof(FigureSettings) + alignment - 1) / alignment * alignment;
    if (!model_buffer.create(3 * model_stride, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true) ||
        !lighting_buffer.create(sizeof(LightingSettings), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, true))
        return false;

    if (!enamel.load("textures/enamel.png") || !brass.load("textures/specular.png", VK_FORMAT_R8G8B8A8_UNORM) ||
        !glow.load("textures/emissive.png") || !wood.load("textures/wood.png") ||
        !tiles.load("textures/tiles.png") || !black.load("textures/black.png"))
        return false;

    VkSamplerCreateInfo si{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    si.minFilter = si.magFilter = VK_FILTER_LINEAR;
    si.addressModeU = si.addressModeV = si.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    if (vkCreateSampler(context.device, &si, nullptr, &sampler) != VK_SUCCESS) return false;

    constexpr auto frag = VK_SHADER_STAGE_FRAGMENT_BIT;
    constexpr auto texture = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    VkDescriptorSetLayoutBinding bindings[] = {
        {0, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 1, frag | VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {1, VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 1, frag | VK_SHADER_STAGE_VERTEX_BIT, nullptr},
        {2, texture, 1, frag, nullptr},
        {3, texture, 1, frag, nullptr},
        {4, texture, 1, frag, nullptr},
        {5, texture, 1, frag, nullptr}
    };
    VkDescriptorSetLayoutCreateInfo layout{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    layout.bindingCount = 6;
    layout.pBindings = bindings;
    if (vkCreateDescriptorSetLayout(context.device, &layout, nullptr, &material_layout) != VK_SUCCESS)
        return false;

    VkDescriptorPoolSize sizes[] = {
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 3},
        {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER_DYNAMIC, 3},
        {texture, 12}
    };
    VkDescriptorPoolCreateInfo pool{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    pool.maxSets = 3;
    pool.poolSizeCount = 3;
    pool.pPoolSizes = sizes;
    if (vkCreateDescriptorPool(context.device, &pool, nullptr, &material_pool) != VK_SUCCESS) return false;

    VkDescriptorBufferInfo light{lighting_buffer.handle, 0, sizeof(LightingSettings)};
    VkDescriptorBufferInfo model{model_buffer.handle, 0, sizeof(FigureSettings)};
    VkImageView maps[3][3] = {
        {enamel.view, brass.view, glow.view},
        {wood.view, black.view, black.view},
        {tiles.view, black.view, black.view}
    };
    for (int i = 0; i < 3; ++i) {
        VkDescriptorSetAllocateInfo alloc{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
        alloc.descriptorPool = material_pool;
        alloc.descriptorSetCount = 1;
        alloc.pSetLayouts = &material_layout;
        if (vkAllocateDescriptorSets(context.device, &alloc, &materials[i]) != VK_SUCCESS) return false;

        VkDescriptorImageInfo images[4]{};
        VkWriteDescriptorSet writes[6]{};
        for (int j = 0; j < 6; ++j) {
            auto& write = writes[j];
            write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            write.dstSet = materials[i];
            write.dstBinding = j;
            write.descriptorCount = 1;
            write.descriptorType = bindings[j].descriptorType;
            if (j < 2) {
                write.pBufferInfo = j == 0 ? &light : &model;
            } else {
                images[j-2] = j == 5
                    ? VkDescriptorImageInfo{shadow.sampler, shadow.depth.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}
                    : VkDescriptorImageInfo{sampler, maps[i][j-2], VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
                write.pImageInfo = &images[j-2];
            }
        }
        vkUpdateDescriptorSets(context.device, 6, writes, 0, nullptr);
    }
    return true;
}

bool create_graphics_pipeline(){
	VkPipelineShaderStageCreateInfo shader_stages[2]{};

	shader_stages[0].sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shader_stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    shader_stages[0].module = vertex_shader;
    shader_stages[0].pName = "main";

	shader_stages[1].sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    shader_stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    shader_stages[1].module = fragment_shader;
    shader_stages[1].pName = "main";

	VkPipelineVertexInputStateCreateInfo vertex_input{};
    vertex_input.sType =
        VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;

    VkVertexInputBindingDescription binding{0, sizeof(Vertex), VK_VERTEX_INPUT_RATE_VERTEX};
    VkVertexInputAttributeDescription attributes[] = {
        {0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, position)},
        {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Vertex, normal)},
        {2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Vertex, uv)}
    };
    vertex_input.vertexBindingDescriptionCount = 1;
    vertex_input.pVertexBindingDescriptions = &binding;
    vertex_input.vertexAttributeDescriptionCount = 3;
    vertex_input.pVertexAttributeDescriptions = attributes;

    VkPipelineInputAssemblyStateCreateInfo input_assembly{};
    input_assembly.sType =
        VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    input_assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

	VkPipelineViewportStateCreateInfo viewport_state{};
	viewport_state.sType =
		VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
	viewport_state.viewportCount = 1;
	viewport_state.scissorCount = 1;

	const VkDynamicState dynamic_states[] = {
		VK_DYNAMIC_STATE_VIEWPORT,
		VK_DYNAMIC_STATE_SCISSOR,
        VK_DYNAMIC_STATE_DEPTH_BIAS
	};

	VkPipelineDynamicStateCreateInfo dynamic_state{};
	dynamic_state.sType =
		VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
	dynamic_state.dynamicStateCount = 2;
	dynamic_state.pDynamicStates = dynamic_states;

	VkPipelineRasterizationStateCreateInfo rasterization{};
	rasterization.sType =
		VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
	rasterization.polygonMode = VK_POLYGON_MODE_FILL;
	rasterization.cullMode = VK_CULL_MODE_NONE;
	rasterization.lineWidth = 1.0f;

	VkPipelineMultisampleStateCreateInfo multisampling{};
	multisampling.sType =
		VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
	multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

	VkPipelineDepthStencilStateCreateInfo depth_stencil{};
	depth_stencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
	depth_stencil.depthTestEnable = VK_TRUE;
	depth_stencil.depthWriteEnable = VK_TRUE;
	depth_stencil.depthCompareOp = VK_COMPARE_OP_LESS;

	VkPipelineColorBlendAttachmentState color_attachment{};
	color_attachment.blendEnable = VK_FALSE;
	color_attachment.colorWriteMask =
		VK_COLOR_COMPONENT_R_BIT |
		VK_COLOR_COMPONENT_G_BIT |
		VK_COLOR_COMPONENT_B_BIT |
		VK_COLOR_COMPONENT_A_BIT;

	VkPipelineColorBlendStateCreateInfo color_blend{};
	color_blend.sType =
		VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
	color_blend.attachmentCount = 1;
	color_blend.pAttachments = &color_attachment;

    auto& context = graphics::internal::context;

	VkPushConstantRange settings_range{};
	settings_range.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    settings_range.size = sizeof(Effect);

    VkPipelineLayoutCreateInfo layout_info{};
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layout_info.setLayoutCount = 1;
	layout_info.pSetLayouts = &material_layout;
	layout_info.pushConstantRangeCount = 1;
	layout_info.pPushConstantRanges = &settings_range;

	if (vkCreatePipelineLayout(
			context.device,
			&layout_info,
			nullptr,
			&pipeline_layout
		) != VK_SUCCESS) {
		pipeline_layout = VK_NULL_HANDLE;
		return false;
	}

	VkGraphicsPipelineCreateInfo pipeline_info{};
	pipeline_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
	pipeline_info.stageCount = 2;
	pipeline_info.pStages = shader_stages;
	pipeline_info.pVertexInputState = &vertex_input;
	pipeline_info.pInputAssemblyState = &input_assembly;
	pipeline_info.pViewportState = &viewport_state;
	pipeline_info.pRasterizationState = &rasterization;
	pipeline_info.pMultisampleState = &multisampling;
	pipeline_info.pDepthStencilState = &depth_stencil;
	pipeline_info.pColorBlendState = &color_blend;
	pipeline_info.pDynamicState = &dynamic_state;
	pipeline_info.layout = pipeline_layout;
	pipeline_info.renderPass = context.render_pass;
	pipeline_info.subpass = 0;

	VkResult result = vkCreateGraphicsPipelines(
		context.device,
		VK_NULL_HANDLE,
		1,
		&pipeline_info,
		nullptr,
		&graphics_pipeline
	);

	if (result != VK_SUCCESS) return false;

    // Reuse the main pipeline state, keeping only positions and depth.
    std::vector<uint32_t> code;
    VkShaderModule module{};
    if (!read_spirv("shaders/shadow.vert.spv", code) || !create_shader_module(code, module))
        return false;
    VkPipelineRenderingCreateInfo rendering{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    rendering.depthAttachmentFormat = ShadowMap::format;
    pipeline_info.pNext = &rendering;
    pipeline_info.renderPass = VK_NULL_HANDLE;
    pipeline_info.stageCount = 1;
    shader_stages[0].module = module;
    vertex_input.vertexAttributeDescriptionCount = 1;
    color_blend.attachmentCount = 0;
    rasterization.depthBiasEnable = VK_TRUE;
    dynamic_state.dynamicStateCount = 3;
    result = vkCreateGraphicsPipelines(context.device, VK_NULL_HANDLE, 1, &pipeline_info, nullptr, &shadow.pipeline);
    vkDestroyShaderModule(context.device, module, nullptr);
    return result == VK_SUCCESS;
}

bool initialize() {
	std::vector<uint32_t> vertex_code;
	std::vector<uint32_t> fragment_code;

	if (!read_spirv("shaders/triangle.vert.spv", vertex_code)) return false;
	if (!read_spirv("shaders/triangle.frag.spv", fragment_code)) return false;

	if (!create_shader_module(vertex_code, vertex_shader)) return false;
	if (!create_shader_module(fragment_code, fragment_shader)){
		vkDestroyShaderModule(graphics::internal::context.device, vertex_shader, nullptr);
		vertex_shader = VK_NULL_HANDLE;
		return false;
	}
	
	if (!create_resources() || !create_graphics_pipeline()) {
		shutdown();
		return false;
	}

	return true;
}

void shutdown() {
	auto& context = graphics::internal::context;
	vkQueueWaitIdle(context.graphics_queue);

	shadow.destroy();
    vkDestroyPipeline(context.device, graphics_pipeline, nullptr);
	vkDestroyPipelineLayout(context.device, pipeline_layout, nullptr);

	vkDestroyDescriptorPool(context.device, material_pool, nullptr);
    vkDestroyDescriptorSetLayout(context.device, material_layout, nullptr);
    vkDestroySampler(context.device, sampler, nullptr);
    for (Texture* tex : {&enamel, &brass, &glow, &wood, &tiles, &black})
        tex->destroy();
    for (Buffer* buffer : {&vertex_buffer, &index_buffer, &lighting_buffer, &model_buffer})
        buffer->destroy();

    vkDestroyShaderModule(context.device, fragment_shader, nullptr);
	vkDestroyShaderModule(context.device, vertex_shader, nullptr);
	graphics_pipeline = VK_NULL_HANDLE;
	pipeline_layout = VK_NULL_HANDLE;

	fragment_shader = VK_NULL_HANDLE;
	vertex_shader = VK_NULL_HANDLE;
}

void update(double time) {
    elapsed = static_cast<float>(time);
    ImGui::SetNextWindowPos({12, 12}, ImGuiCond_FirstUseEver);
    ImGui::Begin("Lab 4", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::Text("Variant 10: dodecahedron");

    ImGui::RadioButton(
        "Orthographic", &figure_settings.perspective, 0
    );
    ImGui::SameLine();
    ImGui::RadioButton(
        "Perspective", &figure_settings.perspective, 1
    );

    ImGui::SliderAngle("Rotation X", &figure_settings.rotation[0], -180.0f, 180.0f);
    ImGui::SliderAngle("Rotation Y", &figure_settings.rotation[1], -180.0f, 180.0f);
    ImGui::SliderAngle("Rotation Z", &figure_settings.rotation[2], -180.0f, 180.0f);

    ImGui::SliderFloat3("Position", figure_settings.position, -1.5f, 1.5f);
    ImGui::SliderFloat3("Scale", figure_settings.scale, 0.2f, 1.5f);
    const char* names[] = {"Enamel + brass + glow", "Walnut", "Ceramic tiles"};
    ImGui::Combo("Material A", &selected[0], names, 3);
    ImGui::Checkbox("Animate A", &animated[0]);
    ImGui::Checkbox("Second model", &second_model);
    if (second_model) {
        ImGui::Combo("Material B", &selected[1], names, 3);
        ImGui::Checkbox("Animate B", &animated[1]);
    }

	ImGui::Separator();
	ImGui::Text("Camera");

	ImGui::SliderFloat3(
		"Camera position",
		figure_settings.camera_position,
		-10.0f,
		10.0f
	);

	ImGui::SliderAngle(
		"Camera pitch",
		&figure_settings.camera_rotation[0],
		-80.0f,
		80.0f,
		"%.0f deg",
		ImGuiSliderFlags_AlwaysClamp
	);

	ImGui::SliderAngle(
		"Camera yaw",
		&figure_settings.camera_rotation[1],
		-180.0f,
		180.0f
	);

	ImGui::SliderAngle(
		"Camera roll",
		&figure_settings.camera_rotation[2],
		-180.0f,
		180.0f
	);

	ImGui::SliderFloat(
		"Field of view",
		&figure_settings.camera_fov,
		20.0f,
		100.0f,
		"%.0f deg",
		ImGuiSliderFlags_AlwaysClamp
	);

    if (ImGui::Button("Reset all")) {
        figure_settings = FigureSettings{};
		lighting_settings = LightingSettings{};
        shadow.bias = 1.5f;
        selected[0] = 0;
        selected[1] = 1;
        animated[0] = animated[1] = second_model = false;
    }

    ImGui::End();

	ImGui::SetNextWindowPos({ImGui::GetIO().DisplaySize.x - 12, 12}, ImGuiCond_FirstUseEver, {1, 0});
    ImGui::Begin(
        "Light and material",
		nullptr,
		ImGuiWindowFlags_AlwaysAutoResize
	);

	ImGui::Text("Shadows");
    ImGui::SliderFloat("Ortho width", &lighting_settings.shadow_width, 2.0f, 30.0f,
                       "%.1f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::SliderFloat("Depth bias", &shadow.bias, 0.0f, 6.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
    ImGui::Separator();
    ImGui::Text("Directional light");

	ImGui::SliderFloat3(
		"Light direction", lighting_settings.direction, -1.0f, 1.0f
	);

	ImGui::ColorEdit3("Light color", lighting_settings.color);

	ImGui::SliderFloat(
		"Light intensity", &lighting_settings.color[3],
		0.0f, 3.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp
	);

	ImGui::Separator();
	ImGui::Text("Ambient");

	ImGui::ColorEdit3("Ambient color", lighting_settings.ambient);

	ImGui::SliderFloat(
		"Ambient intensity", &lighting_settings.ambient[3],
		0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp
	);

	ImGui::Separator();
	ImGui::Text("Material");

	ImGui::ColorEdit3("Specular color", lighting_settings.specular);

	ImGui::SliderFloat(
		"Specular strength", &lighting_settings.material[1],
		0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp
	);

	ImGui::SliderFloat(
		"Shininess", &lighting_settings.material[0],
		1.0f, 128.0f, "%.0f", ImGuiSliderFlags_AlwaysClamp
	);

	ImGui::End();
}

void draw_scene(VkCommandBuffer cmd, int count, bool depth_only) {
    VkDeviceSize offset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer.handle, &offset);
    vkCmdBindIndexBuffer(cmd, index_buffer.handle, 0, VK_INDEX_TYPE_UINT16);

    for (int i = 0; i <= count; ++i) {
        const bool floor = i == count;
        const int material = floor ? 1 : selected[i];
        if (!depth_only) {
            const Effect effect{elapsed, !floor && animated[i]};
            vkCmdPushConstants(cmd, pipeline_layout, VK_SHADER_STAGE_FRAGMENT_BIT,
                           0, sizeof(effect), &effect);
        }
        const uint32_t dynamic_offset = (floor ? 2 : i) * model_stride;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS,
                                pipeline_layout, 0, 1, &materials[material], 1, &dynamic_offset);
        vkCmdDrawIndexed(cmd, floor ? 6 : 108, 1, floor ? 108 : 0, 0, 0);
    }
}

void render(const graphics::internal::FrameData& fd) {
	const int count = second_model ? 2 : 1;
    bool uploaded = lighting_buffer.write(&lighting_settings, sizeof(lighting_settings));
    for (int i = 0; i < count; ++i) {
        FigureSettings model = figure_settings;
        if (second_model) {
            for (int k = 0; k < 3; ++k) model.scale[k] *= 0.48f;
            model.position[0] += i == 0 ? -0.9f : 0.9f;
        }
        uploaded = uploaded && model_buffer.write(&model, sizeof(model), i * model_stride);
    }

    FigureSettings floor = figure_settings;
    std::fill_n(floor.rotation, 3, 0.0f);
    std::fill_n(floor.position, 3, 0.0f);
    std::fill_n(floor.scale, 3, 1.0f);
    uploaded = uploaded && model_buffer.write(&floor, sizeof(floor), 2 * model_stride);

    vkResetCommandBuffer(fd.command_buffer, 0);

	VkCommandBufferBeginInfo begin_info{};
	begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;

	vkBeginCommandBuffer(fd.command_buffer, &begin_info);

    shadow.begin(fd.command_buffer);
    if (uploaded) draw_scene(fd.command_buffer, count, true);
    shadow.end(fd.command_buffer);

	VkClearValue clear_values[2]{};
	clear_values[0].color = {{0.1f, 0.1f, 0.2f, 1.0f}};
	clear_values[1].depthStencil = {1.0f, 0};

	VkRenderPassBeginInfo pass_info{};
	pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
	pass_info.renderPass = graphics::internal::context.render_pass;
	pass_info.framebuffer = fd.framebuffer;
	pass_info.renderArea.extent = graphics::internal::context.swapchain_extent;
	pass_info.clearValueCount = 2;
	pass_info.pClearValues = clear_values;

	vkCmdBeginRenderPass(
		fd.command_buffer,
		&pass_info,
		VK_SUBPASS_CONTENTS_INLINE
	);

	auto& context = graphics::internal::context;

	vkCmdBindPipeline(
		fd.command_buffer,
		VK_PIPELINE_BIND_POINT_GRAPHICS,
		graphics_pipeline
	);

	const float side = static_cast<float>(
    std::min(
        context.swapchain_extent.width,
        context.swapchain_extent.height
    	)
	);

	VkViewport viewport{};
	viewport.x =
		(static_cast<float>(context.swapchain_extent.width) - side) * 0.5f;
	viewport.y =
		(static_cast<float>(context.swapchain_extent.height) - side) * 0.5f;
	viewport.width = side;
	viewport.height = side;
	viewport.minDepth = 0.0f;
	viewport.maxDepth = 1.0f;

	vkCmdSetViewport(fd.command_buffer, 0, 1, &viewport);

	VkRect2D scissor{};
	scissor.extent = context.swapchain_extent;

	vkCmdSetScissor(fd.command_buffer, 0, 1, &scissor);

	if (uploaded) draw_scene(fd.command_buffer, count, false);

    vkCmdEndRenderPass(fd.command_buffer);
	vkEndCommandBuffer(fd.command_buffer);
}

} // namespace application
