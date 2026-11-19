#include "application.hpp"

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

struct FigureSettings {
    float color[4] = {0.55f, 0.80f, 1.0f, 0.28f};
    float rotation[4] = {0.35f, 0.55f, 0.0f, 0.0f};
    float position[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float scale[4] = {1.0f, 1.0f, 1.0f, 0.0f};

	float camera_position[4] = {0.0f, 0.0f, 5.0f, 0.0f};
    float camera_rotation[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float camera_fov = 50.0f;

    int32_t perspective = 1;
	int32_t crystal_pass = 0;
};

FigureSettings figure_settings;

struct LightingSettings {
    float direction[4] = {0.0f, 0.74f, -0.68f, 0.0f};
    float color[4] = {1.0f, 1.0f, 1.0f, 0.8f};
    float ambient[4] = {1.0f, 1.0f, 1.0f, 0.06f};
    float specular[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    float material[4] = {96.0f, 1.0f, 0.0f, 0.0f};
};

LightingSettings lighting_settings;

VkBuffer lighting_buffer = VK_NULL_HANDLE;
VmaAllocation lighting_allocation = nullptr;

VkDescriptorSetLayout lighting_layout = VK_NULL_HANDLE;
VkDescriptorPool lighting_pool = VK_NULL_HANDLE;
VkDescriptorSet lighting_set = VK_NULL_HANDLE;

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

bool create_lighting_resources() {
    auto& context = graphics::internal::context;

    VkDescriptorSetLayoutBinding binding{};
    binding.binding = 0;
    binding.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    binding.descriptorCount = 1;
    binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layout_info{};
    layout_info.sType =
        VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout_info.bindingCount = 1;
    layout_info.pBindings = &binding;

    if (vkCreateDescriptorSetLayout(
            context.device,
            &layout_info,
            nullptr,
            &lighting_layout
        ) != VK_SUCCESS) {
        lighting_layout = VK_NULL_HANDLE;
        return false;
    }

    VkBufferCreateInfo buffer_info{};
    buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    buffer_info.size = sizeof(lighting_settings);
    buffer_info.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
    buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    VmaAllocationCreateInfo allocation_info{};
    allocation_info.usage = VMA_MEMORY_USAGE_AUTO;
    allocation_info.flags =
        VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT |
        VMA_ALLOCATION_CREATE_MAPPED_BIT;

    if (vmaCreateBuffer(
            context.allocator,
            &buffer_info,
            &allocation_info,
            &lighting_buffer,
            &lighting_allocation,
            nullptr
        ) != VK_SUCCESS) {
        lighting_buffer = VK_NULL_HANDLE;
        lighting_allocation = nullptr;
        return false;
    }

    VkDescriptorPoolSize pool_size{};
    pool_size.type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    pool_size.descriptorCount = 1;

    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.maxSets = 1;
    pool_info.poolSizeCount = 1;
    pool_info.pPoolSizes = &pool_size;

    if (vkCreateDescriptorPool(
            context.device,
            &pool_info,
            nullptr,
            &lighting_pool
        ) != VK_SUCCESS) {
        lighting_pool = VK_NULL_HANDLE;
        return false;
    }

    VkDescriptorSetAllocateInfo set_info{};
    set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_info.descriptorPool = lighting_pool;
    set_info.descriptorSetCount = 1;
    set_info.pSetLayouts = &lighting_layout;

    if (vkAllocateDescriptorSets(
            context.device,
            &set_info,
            &lighting_set
        ) != VK_SUCCESS) {
        lighting_set = VK_NULL_HANDLE;
        return false;
    }

    VkDescriptorBufferInfo descriptor_buffer{};
    descriptor_buffer.buffer = lighting_buffer;
    descriptor_buffer.offset = 0;
    descriptor_buffer.range = sizeof(lighting_settings);

    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = lighting_set;
    write.dstBinding = 0;
    write.descriptorCount = 1;
    write.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    write.pBufferInfo = &descriptor_buffer;

    vkUpdateDescriptorSets(context.device, 1, &write, 0, nullptr);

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
		VK_DYNAMIC_STATE_SCISSOR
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
	depth_stencil.depthWriteEnable = VK_FALSE;
	depth_stencil.depthCompareOp = VK_COMPARE_OP_LESS;

	VkPipelineColorBlendAttachmentState color_attachment{};
	color_attachment.blendEnable = VK_TRUE;

	color_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
	color_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	color_attachment.colorBlendOp = VK_BLEND_OP_ADD;

	color_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
	color_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
	color_attachment.alphaBlendOp = VK_BLEND_OP_ADD;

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
	settings_range.stageFlags =
		VK_SHADER_STAGE_VERTEX_BIT |
		VK_SHADER_STAGE_FRAGMENT_BIT;
	settings_range.offset = 0;
	settings_range.size = sizeof(figure_settings);

	VkPipelineLayoutCreateInfo layout_info{};
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
	layout_info.setLayoutCount = 1;
	layout_info.pSetLayouts = &lighting_layout;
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
	
	if (!create_lighting_resources() || !create_graphics_pipeline()) {
		shutdown();
		return false;
	}

	return true;
}

void shutdown() {
	auto& context = graphics::internal::context;
	vkQueueWaitIdle(context.graphics_queue);

	vkDestroyPipeline(context.device, graphics_pipeline, nullptr);
	vkDestroyPipelineLayout(context.device, pipeline_layout, nullptr);

	vkDestroyDescriptorPool(context.device, lighting_pool, nullptr);
	vkDestroyDescriptorSetLayout(context.device, lighting_layout, nullptr);

	if (lighting_buffer != VK_NULL_HANDLE) {
		vmaDestroyBuffer(
			context.allocator,
			lighting_buffer,
			lighting_allocation
		);
	}

	lighting_set = VK_NULL_HANDLE;
	lighting_pool = VK_NULL_HANDLE;
	lighting_layout = VK_NULL_HANDLE;
	lighting_buffer = VK_NULL_HANDLE;
	lighting_allocation = nullptr;

	vkDestroyShaderModule(context.device, fragment_shader, nullptr);
	vkDestroyShaderModule(context.device, vertex_shader, nullptr);
	graphics_pipeline = VK_NULL_HANDLE;
	pipeline_layout = VK_NULL_HANDLE;

	fragment_shader = VK_NULL_HANDLE;
	vertex_shader = VK_NULL_HANDLE;
}

void update([[maybe_unused]] double time) {
    ImGui::Begin("Lab 2", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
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
    ImGui::ColorEdit3("Albedo", figure_settings.color);
	ImGui::SliderFloat(
		"Opacity",
		&figure_settings.color[3],
		0.0f,
		1.0f,
		"%.2f",
		ImGuiSliderFlags_AlwaysClamp
	);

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
    }

    ImGui::End();

	ImGui::Begin(
		"Light and material",
		nullptr,
		ImGuiWindowFlags_AlwaysAutoResize
	);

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

void render(const graphics::internal::FrameData& fd) {
	const VkResult upload_result = vmaCopyMemoryToAllocation(
		graphics::internal::context.allocator,
		&lighting_settings,
		lighting_allocation,
		0,
		sizeof(lighting_settings)
	);

	vkResetCommandBuffer(fd.command_buffer, 0);

	VkCommandBufferBeginInfo begin_info{};
	begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;

	vkBeginCommandBuffer(fd.command_buffer, &begin_info);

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

	vkCmdSetViewport(fd.command_buffer, 0, 1, &viewport);

	VkRect2D scissor{};
	scissor.extent = context.swapchain_extent;

	vkCmdSetScissor(fd.command_buffer, 0, 1, &scissor);

	

	vkCmdBindDescriptorSets(
		fd.command_buffer,
		VK_PIPELINE_BIND_POINT_GRAPHICS,
		pipeline_layout,
		0,
		1,
		&lighting_set,
		0,
		nullptr
	);

	if (upload_result == VK_SUCCESS) {
		for (int32_t pass = 0; pass < 2; ++pass) {
			figure_settings.crystal_pass = pass;

			vkCmdPushConstants(
				fd.command_buffer,
				pipeline_layout,
				VK_SHADER_STAGE_VERTEX_BIT |
				VK_SHADER_STAGE_FRAGMENT_BIT,
				0,
				sizeof(figure_settings),
				&figure_settings
			);

			vkCmdDraw(fd.command_buffer, 108, 1, 0, 0);
		}
	}

	vkCmdEndRenderPass(fd.command_buffer);
	vkEndCommandBuffer(fd.command_buffer);
}

} // namespace application