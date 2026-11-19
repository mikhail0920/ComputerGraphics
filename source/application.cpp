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
    float color[4] = {0.0f, 1.0f, 0.0f, 1.0f};
    float rotation[4] = {0.35f, 0.55f, 0.0f, 0.0f};
    float position[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float scale[4] = {1.0f, 1.0f, 1.0f, 0.0f};
    int32_t perspective = 0;
};

FigureSettings figure_settings;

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
	settings_range.stageFlags =
		VK_SHADER_STAGE_VERTEX_BIT |
		VK_SHADER_STAGE_FRAGMENT_BIT;
	settings_range.offset = 0;
	settings_range.size = sizeof(figure_settings);

	VkPipelineLayoutCreateInfo layout_info{};
	layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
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
	
	if (!create_graphics_pipeline()) {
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

	vkDestroyShaderModule(context.device, fragment_shader, nullptr);
	vkDestroyShaderModule(context.device, vertex_shader, nullptr);
	graphics_pipeline = VK_NULL_HANDLE;
	pipeline_layout = VK_NULL_HANDLE;

	fragment_shader = VK_NULL_HANDLE;
	vertex_shader = VK_NULL_HANDLE;
}

void update([[maybe_unused]] double time) {
    ImGui::Begin("Lab 1", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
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
    ImGui::ColorEdit3("Figure color", figure_settings.color);

    if (ImGui::Button("Reset all")) {
        figure_settings = FigureSettings{};
    }

    ImGui::End();
}

void render(const graphics::internal::FrameData& fd) {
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

	vkCmdEndRenderPass(fd.command_buffer);
	vkEndCommandBuffer(fd.command_buffer);
}

} // namespace application