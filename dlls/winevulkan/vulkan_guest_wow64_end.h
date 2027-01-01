/* Centralized WoW64 guest-window dispatch wrappers for winevulkan.
 * Included directly before __wine_unix_call_wow64_funcs[] in vulkan_thunks.c.
 * - Identity mode: delegates directly to original thunk32_*.
 * - Window mode: validates guest layout, pre-checks top-level PTR32 args & pNext chains,
 *   full-span encodes vkMapMemory/vkMapMemory2 mappings, and explicitly rejects unadapted
 *   host-pointer/vendor thunks with STATUS_NOT_SUPPORTED.
 */
#ifndef UMESHU_WINEVULKAN_WOW64_END_H
#define UMESHU_WINEVULKAN_WOW64_END_H

#undef WINE_VK_GUEST_PERF
#ifdef _WIN64

#define WINE_VK_WOW64_UNADAPTED(fn) \
static NTSTATUS umeshu_##fn(void *args) { return wine_vk_guest_call_unadapted((fn), args, #fn); }

#define WINE_VK_WOW64_ADAPTED0(fn) \
static NTSTATUS umeshu_##fn(void *args) { return wine_vk_guest_call_adapted((fn), args, 0, 0, NULL, 0); }

#define WINE_VK_WOW64_ADAPTED(fn, req, pnext, ...) \
static NTSTATUS umeshu_##fn(void *args) \
{ \
    static const uint8_t offs[] = { __VA_ARGS__ }; \
    return wine_vk_guest_call_adapted((fn), args, (req), (pnext), offs, (unsigned int)ARRAY_SIZE(offs)); \
}

#define WINE_VK_WOW64_CMDPOOL(fn, pool_off, req, pnext, ...) \
static NTSTATUS umeshu_##fn(void *args) \
{ \
    static const uint8_t offs[] = { __VA_ARGS__ }; \
    return wine_vk_guest_call_cmdpool((fn), args, (pool_off), (req), (pnext), offs, (unsigned int)ARRAY_SIZE(offs)); \
}

static NTSTATUS umeshu_thunk32_vkMapMemory(void *args) { return wine_vk_guest_call_map_memory(thunk32_vkMapMemory, args); }
static NTSTATUS umeshu_thunk32_vkMapMemory2(void *args) { return wine_vk_guest_call_map_memory2(thunk32_vkMapMemory2, args, FALSE); }
static NTSTATUS umeshu_thunk32_vkMapMemory2KHR(void *args) { return wine_vk_guest_call_map_memory2(thunk32_vkMapMemory2KHR, args, TRUE); }

WINE_VK_WOW64_ADAPTED(thunk32_vkAcquireNextImage2KHR, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkAcquireNextImageKHR, 1u, 0u, 0, 40)
WINE_VK_WOW64_ADAPTED(thunk32_vkAcquirePerformanceConfigurationINTEL, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkAcquireProfilingLockKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkAllocateCommandBuffers, 3u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkAllocateDescriptorSets, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkAllocateMemory, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkAntiLagUpdateAMD, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkBeginCommandBuffer, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkBindAccelerationStructureMemoryNV, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkBindBufferMemory, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkBindBufferMemory2, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkBindBufferMemory2KHR, 1u, 0u, 0, 8)
WINE_VK_WOW64_UNADAPTED(thunk32_vkBindDataGraphPipelineSessionMemoryARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkBindImageMemory, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkBindImageMemory2, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkBindImageMemory2KHR, 1u, 0u, 0, 8)
WINE_VK_WOW64_UNADAPTED(thunk32_vkBindOpticalFlowSessionImageNV)
WINE_VK_WOW64_UNADAPTED(thunk32_vkBindTensorMemoryARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkBindVideoSessionMemoryKHR, 1u, 0u, 0, 20)
WINE_VK_WOW64_UNADAPTED(thunk32_vkBuildAccelerationStructuresKHR)
WINE_VK_WOW64_UNADAPTED(thunk32_vkBuildMicromapsEXT)
WINE_VK_WOW64_ADAPTED(thunk32_vkClearShaderInstrumentationMetricsARM, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkCmdBeginGpaSampleAMD, 1u, 2u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkCmdBeginGpaSessionAMD, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkCmdEndGpaSessionAMD, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkCmdSetPerformanceMarkerINTEL, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkCmdSetPerformanceOverrideINTEL, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkCmdSetPerformanceStreamMarkerINTEL, 1u, 2u, 0, 4)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCompileDeferredNV)
WINE_VK_WOW64_ADAPTED(thunk32_vkConvertCooperativeVectorMatrixEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkConvertCooperativeVectorMatrixNV, 1u, 2u, 0, 4)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCopyAccelerationStructureKHR)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCopyAccelerationStructureToMemoryKHR)
WINE_VK_WOW64_ADAPTED(thunk32_vkCopyImageToImage, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkCopyImageToImageEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCopyImageToMemory)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCopyImageToMemoryEXT)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCopyMemoryToAccelerationStructureKHR)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCopyMemoryToImage)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCopyMemoryToImageEXT)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCopyMemoryToMicromapEXT)
WINE_VK_WOW64_ADAPTED(thunk32_vkCopyMicromapEXT, 1u, 2u, 0, 16)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCopyMicromapToMemoryEXT)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateAccelerationStructure2KHR, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateAccelerationStructureKHR, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateAccelerationStructureNV, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateBuffer, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateBufferView, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateCommandPool, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateComputePipelines, 1u, 0u, 0, 20, 28)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateCuFunctionNVX, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateCuModuleNVX, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCreateDataGraphPipelineSessionARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCreateDataGraphPipelinesARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateDebugReportCallbackEXT, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateDebugUtilsMessengerEXT, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCreateDeferredOperationKHR)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateDescriptorPool, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateDescriptorSetLayout, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateDescriptorUpdateTemplate, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateDescriptorUpdateTemplateKHR, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateDevice, 9u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateEvent, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateFence, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateFramebuffer, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateGpaSessionAMD, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateGraphicsPipelines, 1u, 0u, 0, 20, 28)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateImage, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateImageView, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateIndirectCommandsLayoutEXT, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateIndirectCommandsLayoutNV, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateIndirectExecutionSetEXT, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateInstance, 4u, 1u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateMicromapEXT, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCreateOpticalFlowSessionNV)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCreatePipelineBinariesKHR)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreatePipelineCache, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreatePipelineLayout, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreatePrivateDataSlot, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreatePrivateDataSlotEXT, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateQueryPool, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateRayTracingPipelinesKHR, 1u, 0u, 0, 28, 36)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateRayTracingPipelinesNV, 1u, 0u, 0, 20, 28)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateRenderPass, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateRenderPass2, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateRenderPass2KHR, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateSampler, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateSamplerYcbcrConversion, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateSamplerYcbcrConversionKHR, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateSemaphore, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateShaderInstrumentationARM, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateShaderModule, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateShadersEXT, 1u, 0u, 0, 8, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateSwapchainKHR, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCreateTensorARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkCreateTensorViewARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateValidationCacheEXT, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateVideoSessionKHR, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateVideoSessionParametersKHR, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkCreateWin32SurfaceKHR, 1u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkDebugMarkerSetObjectNameEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkDebugMarkerSetObjectTagEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkDebugReportMessageEXT, 1u, 0u, 0, 32, 36)
WINE_VK_WOW64_UNADAPTED(thunk32_vkDeferredOperationJoinKHR)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyAccelerationStructureKHR, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyAccelerationStructureNV, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyBuffer, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyBufferView, 1u, 0u, 0)
WINE_VK_WOW64_CMDPOOL(thunk32_vkDestroyCommandPool, 8, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyCuFunctionNVX, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyCuModuleNVX, 1u, 0u, 0)
WINE_VK_WOW64_UNADAPTED(thunk32_vkDestroyDataGraphPipelineSessionARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyDebugReportCallbackEXT, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyDebugUtilsMessengerEXT, 1u, 0u, 0, 16)
WINE_VK_WOW64_UNADAPTED(thunk32_vkDestroyDeferredOperationKHR)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyDescriptorPool, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyDescriptorSetLayout, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyDescriptorUpdateTemplate, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyDescriptorUpdateTemplateKHR, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyDevice, 1u, 0u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyEvent, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyFence, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyFramebuffer, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyGpaSessionAMD, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyImage, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyImageView, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyIndirectCommandsLayoutEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyIndirectCommandsLayoutNV, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyIndirectExecutionSetEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyInstance, 1u, 0u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyMicromapEXT, 1u, 0u, 0)
WINE_VK_WOW64_UNADAPTED(thunk32_vkDestroyOpticalFlowSessionNV)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyPipeline, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyPipelineBinaryKHR, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyPipelineCache, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyPipelineLayout, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyPrivateDataSlot, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyPrivateDataSlotEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyQueryPool, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyRenderPass, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroySampler, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroySamplerYcbcrConversion, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroySamplerYcbcrConversionKHR, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroySemaphore, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyShaderEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyShaderInstrumentationARM, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyShaderModule, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroySurfaceKHR, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroySwapchainKHR, 1u, 0u, 0, 16)
WINE_VK_WOW64_UNADAPTED(thunk32_vkDestroyTensorARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkDestroyTensorViewARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyValidationCacheEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyVideoSessionKHR, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDestroyVideoSessionParametersKHR, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkDeviceWaitIdle, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkEndCommandBuffer, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumerateDeviceExtensionProperties, 1u, 0u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumerateDeviceLayerProperties, 1u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumerateInstanceExtensionProperties, 0u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumerateInstanceVersion, 0u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumeratePhysicalDeviceGroups, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumeratePhysicalDeviceGroupsKHR, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumeratePhysicalDeviceQueueFamilyPerformanceCountersByRegionARM, 3u, 0u, 0, 8, 12, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumeratePhysicalDeviceQueueFamilyPerformanceQueryCountersKHR, 3u, 0u, 0, 8, 12, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumeratePhysicalDeviceShaderInstrumentationMetricsARM, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkEnumeratePhysicalDevices, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkFlushMappedMemoryRanges, 1u, 0u, 0, 8)
WINE_VK_WOW64_CMDPOOL(thunk32_vkFreeCommandBuffers, 8, 1u, 0u, 0, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkFreeDescriptorSets, 1u, 0u, 0, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkFreeMemory, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetAccelerationStructureBuildSizesKHR, 1u, 10u, 0, 8, 12, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetAccelerationStructureDeviceAddressKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetAccelerationStructureHandleNV, 1u, 0u, 0, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetAccelerationStructureMemoryRequirementsNV, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetAccelerationStructureOpaqueCaptureDescriptorDataEXT, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetBufferDeviceAddress, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetBufferDeviceAddressEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetBufferDeviceAddressKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetBufferMemoryRequirements, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetBufferMemoryRequirements2, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetBufferMemoryRequirements2KHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetBufferOpaqueCaptureAddress, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetBufferOpaqueCaptureAddressKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetBufferOpaqueCaptureDescriptorDataEXT, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetCalibratedTimestampsEXT, 1u, 0u, 0, 8, 12, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetCalibratedTimestampsKHR, 1u, 0u, 0, 8, 12, 16)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetClusterAccelerationStructureBuildSizesNV)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDataGraphPipelineAvailablePropertiesARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDataGraphPipelinePropertiesARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDataGraphPipelineSessionBindPointRequirementsARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDataGraphPipelineSessionMemoryRequirementsARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDeferredOperationMaxConcurrencyKHR)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDeferredOperationResultKHR)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDescriptorSetHostMappingVALVE)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDescriptorSetLayoutBindingOffsetEXT, 1u, 0u, 0, 20)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDescriptorSetLayoutHostMappingInfoVALVE)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDescriptorSetLayoutSizeEXT, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDescriptorSetLayoutSupport, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDescriptorSetLayoutSupportKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceAccelerationStructureCompatibilityKHR, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceBufferMemoryRequirements, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceBufferMemoryRequirementsKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceCombinedImageSamplerIndexNVX, 1u, 0u, 0)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDeviceFaultDebugInfoKHR)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDeviceFaultInfoEXT)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDeviceFaultReportsKHR)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceGroupPeerMemoryFeatures, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceGroupPeerMemoryFeaturesKHR, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceGroupPresentCapabilitiesKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceGroupSurfacePresentModesKHR, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceImageMemoryRequirements, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceImageMemoryRequirementsKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceImageSparseMemoryRequirements, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceImageSparseMemoryRequirementsKHR, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceImageSubresourceLayout, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceImageSubresourceLayoutKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceMemoryCommitment, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceMemoryOpaqueCaptureAddress, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceMemoryOpaqueCaptureAddressKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceMicromapCompatibilityEXT, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceQueue, 3u, 0u, 0, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceQueue2, 5u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDeviceSubpassShadingMaxWorkgroupSizeHUAWEI, 1u, 0u, 0, 16)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetDeviceTensorMemoryRequirementsARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetDynamicRenderingTilePropertiesQCOM, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetEncodedVideoSessionParametersKHR, 9u, 6u, 0, 4, 8, 12, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetEventStatus, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetFenceStatus, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetFenceWin32HandleKHR, 5u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetFramebufferTilePropertiesQCOM, 3u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetGeneratedCommandsMemoryRequirementsEXT, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetGeneratedCommandsMemoryRequirementsNV, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetGpaDeviceClockInfoAMD, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetGpaSessionResultsAMD, 3u, 0u, 0, 20, 24)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetGpaSessionStatusAMD, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageMemoryRequirements, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageMemoryRequirements2, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageMemoryRequirements2KHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetImageOpaqueCaptureDataEXT)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageOpaqueCaptureDescriptorDataEXT, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageSparseMemoryRequirements, 3u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageSparseMemoryRequirements2, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageSparseMemoryRequirements2KHR, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageSubresourceLayout, 1u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageSubresourceLayout2, 1u, 6u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageSubresourceLayout2EXT, 1u, 6u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageSubresourceLayout2KHR, 1u, 6u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageViewAddressNVX, 1u, 2u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageViewHandle64NVX, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageViewHandleNVX, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetImageViewOpaqueCaptureDescriptorDataEXT, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetLatencyTimingsLegacyNV, 1u, 0u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetLatencyTimingsNV, 1u, 2u, 0, 16)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetMemoryHostPointerPropertiesEXT)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetMemoryWin32HandleKHR, 5u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetMemoryWin32HandlePropertiesKHR, 1u, 2u, 0, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetMicromapBuildSizesEXT, 1u, 6u, 0, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPartitionedAccelerationStructuresBuildSizesNV, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPastPresentationTimingEXT, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPerformanceParameterINTEL, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceCalibrateableTimeDomainsEXT, 1u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceCalibrateableTimeDomainsKHR, 1u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceCooperativeMatrixFlexibleDimensionsPropertiesNV, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceCooperativeMatrixProperties2EXT, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceCooperativeMatrixPropertiesNV, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceCooperativeVectorPropertiesEXT, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceCooperativeVectorPropertiesNV, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceDescriptorSizeEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceExternalBufferProperties, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceExternalBufferPropertiesKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceExternalFenceProperties, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceExternalFencePropertiesKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceExternalSemaphoreProperties, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceExternalSemaphorePropertiesKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetPhysicalDeviceExternalTensorPropertiesARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceFeatures, 1u, 0u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceFeatures2, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceFeatures2KHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceFormatProperties, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceFormatProperties2, 1u, 2u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceFormatProperties2KHR, 1u, 2u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceFragmentShadingRatesKHR, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceImageFormatProperties, 1u, 0u, 0, 24)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceImageFormatProperties2, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceImageFormatProperties2KHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceMemoryProperties, 1u, 0u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceMemoryProperties2, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceMemoryProperties2KHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceMultisamplePropertiesEXT, 1u, 2u, 0, 8)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetPhysicalDeviceOpticalFlowImageFormatsNV)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDevicePresentRectanglesKHR, 1u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceProperties, 1u, 0u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceProperties2, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceProperties2KHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphEngineOperationPropertiesARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphOpticalFlowImageFormatsARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphProcessingEnginePropertiesARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphPropertiesARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceQueueFamilyPerformanceQueryPassesKHR, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceQueueFamilyProperties, 1u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceQueueFamilyProperties2, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceQueueFamilyProperties2KHR, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSparseImageFormatProperties, 1u, 0u, 0, 24, 28)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSparseImageFormatProperties2, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSparseImageFormatProperties2KHR, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSupportedFramebufferMixedSamplesCombinationsNV, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSurfaceCapabilities2KHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSurfaceCapabilitiesKHR, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSurfaceFormats2KHR, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSurfaceFormatsKHR, 1u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSurfacePresentModesKHR, 1u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceSurfaceSupportKHR, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceToolProperties, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceToolPropertiesEXT, 3u, 0u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceVideoCapabilitiesKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceVideoEncodeQualityLevelPropertiesKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceVideoFormatPropertiesKHR, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPhysicalDeviceWin32PresentationSupportKHR, 1u, 0u, 0)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetPipelineBinaryDataKHR)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPipelineCacheData, 3u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPipelineExecutableInternalRepresentationsKHR, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPipelineExecutablePropertiesKHR, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPipelineExecutableStatisticsKHR, 5u, 2u, 0, 4, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPipelineIndirectDeviceAddressNV, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPipelineIndirectMemoryRequirementsNV, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPipelineKeyKHR, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPipelinePropertiesEXT, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPrivateData, 1u, 0u, 0, 24)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetPrivateDataEXT, 1u, 0u, 0, 24)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetQueryPoolResults, 1u, 0u, 0, 28)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetQueueCheckpointData2NV)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetQueueCheckpointDataNV)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetRayTracingCaptureReplayShaderGroupHandlesKHR, 1u, 0u, 0, 28)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetRayTracingShaderGroupHandlesKHR, 1u, 0u, 0, 28)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetRayTracingShaderGroupHandlesNV, 1u, 0u, 0, 28)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetRayTracingShaderGroupStackSizeKHR, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetRenderAreaGranularity, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetRenderingAreaGranularity, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetRenderingAreaGranularityKHR, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetSamplerOpaqueCaptureDescriptorDataEXT, 1u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetSemaphoreCounterValue, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetSemaphoreCounterValueKHR, 1u, 0u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetSemaphoreWin32HandleKHR, 5u, 2u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetShaderBinaryDataEXT, 3u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetShaderInfoAMD, 3u, 0u, 0, 24, 28)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetShaderInstrumentationValuesARM, 1u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetShaderModuleCreateInfoIdentifierEXT, 1u, 6u, 0, 4, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetShaderModuleIdentifierEXT, 1u, 2u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetSleepStatusLegacyNV, 1u, 0u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetSwapchainImagesKHR, 1u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetSwapchainTimeDomainPropertiesEXT, 1u, 2u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetSwapchainTimingPropertiesEXT, 1u, 2u, 0, 16, 20)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetTensorMemoryRequirementsARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetTensorOpaqueCaptureDataARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetTensorOpaqueCaptureDescriptorDataARM)
WINE_VK_WOW64_UNADAPTED(thunk32_vkGetTensorViewOpaqueCaptureDescriptorDataARM)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetValidationCacheDataEXT, 3u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkGetVideoSessionMemoryRequirementsKHR, 3u, 0u, 0, 16, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkImportFenceWin32HandleKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkImportSemaphoreWin32HandleKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkInitializePerformanceApiINTEL, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkInvalidateMappedMemoryRanges, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkLatencySleepLegacyNV, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkLatencySleepNV, 1u, 2u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkMergePipelineCaches, 1u, 0u, 0, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkMergeValidationCachesEXT, 1u, 0u, 0, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueBeginDebugUtilsLabelEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueBindSparse, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueEndDebugUtilsLabelEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueInsertDebugUtilsLabelEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueNotifyOutOfBandLegacyNV, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueNotifyOutOfBandNV, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueuePresentKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueSetPerfHintQCOM, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueSetPerformanceConfigurationINTEL, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueSubmit, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueSubmit2, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueSubmit2KHR, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkQueueWaitIdle, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkRegisterCustomBorderColorEXT, 1u, 2u, 0, 4, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkReleaseCapturedPipelineDataKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkReleasePerformanceConfigurationINTEL, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkReleaseProfilingLockKHR, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkReleaseSwapchainImagesEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkReleaseSwapchainImagesKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkResetCommandBuffer, 1u, 0u, 0)
WINE_VK_WOW64_CMDPOOL(thunk32_vkResetCommandPool, 8, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkResetDescriptorPool, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkResetEvent, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkResetFences, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkResetGpaSessionAMD, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkResetQueryPool, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkResetQueryPoolEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetDebugUtilsObjectNameEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetDebugUtilsObjectTagEXT, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetDeviceMemoryPriorityEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetEvent, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetGpaDeviceClockModeAMD, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetHdrMetadataEXT, 1u, 0u, 0, 8, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetLatencyMarkerLegacyNV, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetLatencyMarkerNV, 1u, 2u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetLatencySleepModeLegacyNV, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetLatencySleepModeNV, 1u, 2u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetPrivateData, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetPrivateDataEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkSetSwapchainPresentTimingQueueSizeEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkShutdownLatencyDeviceLegacyNV, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkSignalSemaphore, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkSignalSemaphoreKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkSubmitDebugUtilsMessageEXT, 1u, 2u, 0, 12)
WINE_VK_WOW64_ADAPTED(thunk32_vkTransitionImageLayout, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkTransitionImageLayoutEXT, 1u, 0u, 0, 8)
WINE_VK_WOW64_CMDPOOL(thunk32_vkTrimCommandPool, 8, 1u, 0u, 0)
WINE_VK_WOW64_CMDPOOL(thunk32_vkTrimCommandPoolKHR, 8, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkUninitializePerformanceApiINTEL, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkUnmapMemory, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkUnmapMemory2, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkUnmapMemory2KHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkUnregisterCustomBorderColorEXT, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkUpdateDescriptorSetWithTemplateKHR, 1u, 0u, 0, 24)
WINE_VK_WOW64_ADAPTED(thunk32_vkUpdateIndirectExecutionSetPipelineEXT, 1u, 0u, 0, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkUpdateIndirectExecutionSetShaderEXT, 1u, 0u, 0, 20)
WINE_VK_WOW64_ADAPTED(thunk32_vkUpdateVideoSessionParametersKHR, 1u, 2u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkWaitForFences, 1u, 0u, 0, 8)
WINE_VK_WOW64_ADAPTED(thunk32_vkWaitForPresent2KHR, 1u, 2u, 0, 16)
WINE_VK_WOW64_ADAPTED(thunk32_vkWaitForPresentKHR, 1u, 0u, 0)
WINE_VK_WOW64_ADAPTED(thunk32_vkWaitSemaphores, 1u, 2u, 0, 4)
WINE_VK_WOW64_ADAPTED(thunk32_vkWaitSemaphoresKHR, 1u, 2u, 0, 4)
WINE_VK_WOW64_UNADAPTED(thunk32_vkWriteAccelerationStructuresPropertiesKHR)
WINE_VK_WOW64_UNADAPTED(thunk32_vkWriteMicromapsPropertiesEXT)

#define thunk32_vkAcquireNextImage2KHR umeshu_thunk32_vkAcquireNextImage2KHR
#define thunk32_vkAcquireNextImageKHR umeshu_thunk32_vkAcquireNextImageKHR
#define thunk32_vkAcquirePerformanceConfigurationINTEL umeshu_thunk32_vkAcquirePerformanceConfigurationINTEL
#define thunk32_vkAcquireProfilingLockKHR umeshu_thunk32_vkAcquireProfilingLockKHR
#define thunk32_vkAllocateCommandBuffers umeshu_thunk32_vkAllocateCommandBuffers
#define thunk32_vkAllocateDescriptorSets umeshu_thunk32_vkAllocateDescriptorSets
#define thunk32_vkAllocateMemory umeshu_thunk32_vkAllocateMemory
#define thunk32_vkAntiLagUpdateAMD umeshu_thunk32_vkAntiLagUpdateAMD
#define thunk32_vkBeginCommandBuffer umeshu_thunk32_vkBeginCommandBuffer
#define thunk32_vkBindAccelerationStructureMemoryNV umeshu_thunk32_vkBindAccelerationStructureMemoryNV
#define thunk32_vkBindBufferMemory umeshu_thunk32_vkBindBufferMemory
#define thunk32_vkBindBufferMemory2 umeshu_thunk32_vkBindBufferMemory2
#define thunk32_vkBindBufferMemory2KHR umeshu_thunk32_vkBindBufferMemory2KHR
#define thunk32_vkBindDataGraphPipelineSessionMemoryARM umeshu_thunk32_vkBindDataGraphPipelineSessionMemoryARM
#define thunk32_vkBindImageMemory umeshu_thunk32_vkBindImageMemory
#define thunk32_vkBindImageMemory2 umeshu_thunk32_vkBindImageMemory2
#define thunk32_vkBindImageMemory2KHR umeshu_thunk32_vkBindImageMemory2KHR
#define thunk32_vkBindOpticalFlowSessionImageNV umeshu_thunk32_vkBindOpticalFlowSessionImageNV
#define thunk32_vkBindTensorMemoryARM umeshu_thunk32_vkBindTensorMemoryARM
#define thunk32_vkBindVideoSessionMemoryKHR umeshu_thunk32_vkBindVideoSessionMemoryKHR
#define thunk32_vkBuildAccelerationStructuresKHR umeshu_thunk32_vkBuildAccelerationStructuresKHR
#define thunk32_vkBuildMicromapsEXT umeshu_thunk32_vkBuildMicromapsEXT
#define thunk32_vkClearShaderInstrumentationMetricsARM umeshu_thunk32_vkClearShaderInstrumentationMetricsARM
#define thunk32_vkCmdBeginGpaSampleAMD umeshu_thunk32_vkCmdBeginGpaSampleAMD
#define thunk32_vkCmdBeginGpaSessionAMD umeshu_thunk32_vkCmdBeginGpaSessionAMD
#define thunk32_vkCmdEndGpaSessionAMD umeshu_thunk32_vkCmdEndGpaSessionAMD
#define thunk32_vkCmdSetPerformanceMarkerINTEL umeshu_thunk32_vkCmdSetPerformanceMarkerINTEL
#define thunk32_vkCmdSetPerformanceOverrideINTEL umeshu_thunk32_vkCmdSetPerformanceOverrideINTEL
#define thunk32_vkCmdSetPerformanceStreamMarkerINTEL umeshu_thunk32_vkCmdSetPerformanceStreamMarkerINTEL
#define thunk32_vkCompileDeferredNV umeshu_thunk32_vkCompileDeferredNV
#define thunk32_vkConvertCooperativeVectorMatrixEXT umeshu_thunk32_vkConvertCooperativeVectorMatrixEXT
#define thunk32_vkConvertCooperativeVectorMatrixNV umeshu_thunk32_vkConvertCooperativeVectorMatrixNV
#define thunk32_vkCopyAccelerationStructureKHR umeshu_thunk32_vkCopyAccelerationStructureKHR
#define thunk32_vkCopyAccelerationStructureToMemoryKHR umeshu_thunk32_vkCopyAccelerationStructureToMemoryKHR
#define thunk32_vkCopyImageToImage umeshu_thunk32_vkCopyImageToImage
#define thunk32_vkCopyImageToImageEXT umeshu_thunk32_vkCopyImageToImageEXT
#define thunk32_vkCopyImageToMemory umeshu_thunk32_vkCopyImageToMemory
#define thunk32_vkCopyImageToMemoryEXT umeshu_thunk32_vkCopyImageToMemoryEXT
#define thunk32_vkCopyMemoryToAccelerationStructureKHR umeshu_thunk32_vkCopyMemoryToAccelerationStructureKHR
#define thunk32_vkCopyMemoryToImage umeshu_thunk32_vkCopyMemoryToImage
#define thunk32_vkCopyMemoryToImageEXT umeshu_thunk32_vkCopyMemoryToImageEXT
#define thunk32_vkCopyMemoryToMicromapEXT umeshu_thunk32_vkCopyMemoryToMicromapEXT
#define thunk32_vkCopyMicromapEXT umeshu_thunk32_vkCopyMicromapEXT
#define thunk32_vkCopyMicromapToMemoryEXT umeshu_thunk32_vkCopyMicromapToMemoryEXT
#define thunk32_vkCreateAccelerationStructure2KHR umeshu_thunk32_vkCreateAccelerationStructure2KHR
#define thunk32_vkCreateAccelerationStructureKHR umeshu_thunk32_vkCreateAccelerationStructureKHR
#define thunk32_vkCreateAccelerationStructureNV umeshu_thunk32_vkCreateAccelerationStructureNV
#define thunk32_vkCreateBuffer umeshu_thunk32_vkCreateBuffer
#define thunk32_vkCreateBufferView umeshu_thunk32_vkCreateBufferView
#define thunk32_vkCreateCommandPool umeshu_thunk32_vkCreateCommandPool
#define thunk32_vkCreateComputePipelines umeshu_thunk32_vkCreateComputePipelines
#define thunk32_vkCreateCuFunctionNVX umeshu_thunk32_vkCreateCuFunctionNVX
#define thunk32_vkCreateCuModuleNVX umeshu_thunk32_vkCreateCuModuleNVX
#define thunk32_vkCreateDataGraphPipelineSessionARM umeshu_thunk32_vkCreateDataGraphPipelineSessionARM
#define thunk32_vkCreateDataGraphPipelinesARM umeshu_thunk32_vkCreateDataGraphPipelinesARM
#define thunk32_vkCreateDebugReportCallbackEXT umeshu_thunk32_vkCreateDebugReportCallbackEXT
#define thunk32_vkCreateDebugUtilsMessengerEXT umeshu_thunk32_vkCreateDebugUtilsMessengerEXT
#define thunk32_vkCreateDeferredOperationKHR umeshu_thunk32_vkCreateDeferredOperationKHR
#define thunk32_vkCreateDescriptorPool umeshu_thunk32_vkCreateDescriptorPool
#define thunk32_vkCreateDescriptorSetLayout umeshu_thunk32_vkCreateDescriptorSetLayout
#define thunk32_vkCreateDescriptorUpdateTemplate umeshu_thunk32_vkCreateDescriptorUpdateTemplate
#define thunk32_vkCreateDescriptorUpdateTemplateKHR umeshu_thunk32_vkCreateDescriptorUpdateTemplateKHR
#define thunk32_vkCreateDevice umeshu_thunk32_vkCreateDevice
#define thunk32_vkCreateEvent umeshu_thunk32_vkCreateEvent
#define thunk32_vkCreateFence umeshu_thunk32_vkCreateFence
#define thunk32_vkCreateFramebuffer umeshu_thunk32_vkCreateFramebuffer
#define thunk32_vkCreateGpaSessionAMD umeshu_thunk32_vkCreateGpaSessionAMD
#define thunk32_vkCreateGraphicsPipelines umeshu_thunk32_vkCreateGraphicsPipelines
#define thunk32_vkCreateImage umeshu_thunk32_vkCreateImage
#define thunk32_vkCreateImageView umeshu_thunk32_vkCreateImageView
#define thunk32_vkCreateIndirectCommandsLayoutEXT umeshu_thunk32_vkCreateIndirectCommandsLayoutEXT
#define thunk32_vkCreateIndirectCommandsLayoutNV umeshu_thunk32_vkCreateIndirectCommandsLayoutNV
#define thunk32_vkCreateIndirectExecutionSetEXT umeshu_thunk32_vkCreateIndirectExecutionSetEXT
#define thunk32_vkCreateInstance umeshu_thunk32_vkCreateInstance
#define thunk32_vkCreateMicromapEXT umeshu_thunk32_vkCreateMicromapEXT
#define thunk32_vkCreateOpticalFlowSessionNV umeshu_thunk32_vkCreateOpticalFlowSessionNV
#define thunk32_vkCreatePipelineBinariesKHR umeshu_thunk32_vkCreatePipelineBinariesKHR
#define thunk32_vkCreatePipelineCache umeshu_thunk32_vkCreatePipelineCache
#define thunk32_vkCreatePipelineLayout umeshu_thunk32_vkCreatePipelineLayout
#define thunk32_vkCreatePrivateDataSlot umeshu_thunk32_vkCreatePrivateDataSlot
#define thunk32_vkCreatePrivateDataSlotEXT umeshu_thunk32_vkCreatePrivateDataSlotEXT
#define thunk32_vkCreateQueryPool umeshu_thunk32_vkCreateQueryPool
#define thunk32_vkCreateRayTracingPipelinesKHR umeshu_thunk32_vkCreateRayTracingPipelinesKHR
#define thunk32_vkCreateRayTracingPipelinesNV umeshu_thunk32_vkCreateRayTracingPipelinesNV
#define thunk32_vkCreateRenderPass umeshu_thunk32_vkCreateRenderPass
#define thunk32_vkCreateRenderPass2 umeshu_thunk32_vkCreateRenderPass2
#define thunk32_vkCreateRenderPass2KHR umeshu_thunk32_vkCreateRenderPass2KHR
#define thunk32_vkCreateSampler umeshu_thunk32_vkCreateSampler
#define thunk32_vkCreateSamplerYcbcrConversion umeshu_thunk32_vkCreateSamplerYcbcrConversion
#define thunk32_vkCreateSamplerYcbcrConversionKHR umeshu_thunk32_vkCreateSamplerYcbcrConversionKHR
#define thunk32_vkCreateSemaphore umeshu_thunk32_vkCreateSemaphore
#define thunk32_vkCreateShaderInstrumentationARM umeshu_thunk32_vkCreateShaderInstrumentationARM
#define thunk32_vkCreateShaderModule umeshu_thunk32_vkCreateShaderModule
#define thunk32_vkCreateShadersEXT umeshu_thunk32_vkCreateShadersEXT
#define thunk32_vkCreateSwapchainKHR umeshu_thunk32_vkCreateSwapchainKHR
#define thunk32_vkCreateTensorARM umeshu_thunk32_vkCreateTensorARM
#define thunk32_vkCreateTensorViewARM umeshu_thunk32_vkCreateTensorViewARM
#define thunk32_vkCreateValidationCacheEXT umeshu_thunk32_vkCreateValidationCacheEXT
#define thunk32_vkCreateVideoSessionKHR umeshu_thunk32_vkCreateVideoSessionKHR
#define thunk32_vkCreateVideoSessionParametersKHR umeshu_thunk32_vkCreateVideoSessionParametersKHR
#define thunk32_vkCreateWin32SurfaceKHR umeshu_thunk32_vkCreateWin32SurfaceKHR
#define thunk32_vkDebugMarkerSetObjectNameEXT umeshu_thunk32_vkDebugMarkerSetObjectNameEXT
#define thunk32_vkDebugMarkerSetObjectTagEXT umeshu_thunk32_vkDebugMarkerSetObjectTagEXT
#define thunk32_vkDebugReportMessageEXT umeshu_thunk32_vkDebugReportMessageEXT
#define thunk32_vkDeferredOperationJoinKHR umeshu_thunk32_vkDeferredOperationJoinKHR
#define thunk32_vkDestroyAccelerationStructureKHR umeshu_thunk32_vkDestroyAccelerationStructureKHR
#define thunk32_vkDestroyAccelerationStructureNV umeshu_thunk32_vkDestroyAccelerationStructureNV
#define thunk32_vkDestroyBuffer umeshu_thunk32_vkDestroyBuffer
#define thunk32_vkDestroyBufferView umeshu_thunk32_vkDestroyBufferView
#define thunk32_vkDestroyCommandPool umeshu_thunk32_vkDestroyCommandPool
#define thunk32_vkDestroyCuFunctionNVX umeshu_thunk32_vkDestroyCuFunctionNVX
#define thunk32_vkDestroyCuModuleNVX umeshu_thunk32_vkDestroyCuModuleNVX
#define thunk32_vkDestroyDataGraphPipelineSessionARM umeshu_thunk32_vkDestroyDataGraphPipelineSessionARM
#define thunk32_vkDestroyDebugReportCallbackEXT umeshu_thunk32_vkDestroyDebugReportCallbackEXT
#define thunk32_vkDestroyDebugUtilsMessengerEXT umeshu_thunk32_vkDestroyDebugUtilsMessengerEXT
#define thunk32_vkDestroyDeferredOperationKHR umeshu_thunk32_vkDestroyDeferredOperationKHR
#define thunk32_vkDestroyDescriptorPool umeshu_thunk32_vkDestroyDescriptorPool
#define thunk32_vkDestroyDescriptorSetLayout umeshu_thunk32_vkDestroyDescriptorSetLayout
#define thunk32_vkDestroyDescriptorUpdateTemplate umeshu_thunk32_vkDestroyDescriptorUpdateTemplate
#define thunk32_vkDestroyDescriptorUpdateTemplateKHR umeshu_thunk32_vkDestroyDescriptorUpdateTemplateKHR
#define thunk32_vkDestroyDevice umeshu_thunk32_vkDestroyDevice
#define thunk32_vkDestroyEvent umeshu_thunk32_vkDestroyEvent
#define thunk32_vkDestroyFence umeshu_thunk32_vkDestroyFence
#define thunk32_vkDestroyFramebuffer umeshu_thunk32_vkDestroyFramebuffer
#define thunk32_vkDestroyGpaSessionAMD umeshu_thunk32_vkDestroyGpaSessionAMD
#define thunk32_vkDestroyImage umeshu_thunk32_vkDestroyImage
#define thunk32_vkDestroyImageView umeshu_thunk32_vkDestroyImageView
#define thunk32_vkDestroyIndirectCommandsLayoutEXT umeshu_thunk32_vkDestroyIndirectCommandsLayoutEXT
#define thunk32_vkDestroyIndirectCommandsLayoutNV umeshu_thunk32_vkDestroyIndirectCommandsLayoutNV
#define thunk32_vkDestroyIndirectExecutionSetEXT umeshu_thunk32_vkDestroyIndirectExecutionSetEXT
#define thunk32_vkDestroyInstance umeshu_thunk32_vkDestroyInstance
#define thunk32_vkDestroyMicromapEXT umeshu_thunk32_vkDestroyMicromapEXT
#define thunk32_vkDestroyOpticalFlowSessionNV umeshu_thunk32_vkDestroyOpticalFlowSessionNV
#define thunk32_vkDestroyPipeline umeshu_thunk32_vkDestroyPipeline
#define thunk32_vkDestroyPipelineBinaryKHR umeshu_thunk32_vkDestroyPipelineBinaryKHR
#define thunk32_vkDestroyPipelineCache umeshu_thunk32_vkDestroyPipelineCache
#define thunk32_vkDestroyPipelineLayout umeshu_thunk32_vkDestroyPipelineLayout
#define thunk32_vkDestroyPrivateDataSlot umeshu_thunk32_vkDestroyPrivateDataSlot
#define thunk32_vkDestroyPrivateDataSlotEXT umeshu_thunk32_vkDestroyPrivateDataSlotEXT
#define thunk32_vkDestroyQueryPool umeshu_thunk32_vkDestroyQueryPool
#define thunk32_vkDestroyRenderPass umeshu_thunk32_vkDestroyRenderPass
#define thunk32_vkDestroySampler umeshu_thunk32_vkDestroySampler
#define thunk32_vkDestroySamplerYcbcrConversion umeshu_thunk32_vkDestroySamplerYcbcrConversion
#define thunk32_vkDestroySamplerYcbcrConversionKHR umeshu_thunk32_vkDestroySamplerYcbcrConversionKHR
#define thunk32_vkDestroySemaphore umeshu_thunk32_vkDestroySemaphore
#define thunk32_vkDestroyShaderEXT umeshu_thunk32_vkDestroyShaderEXT
#define thunk32_vkDestroyShaderInstrumentationARM umeshu_thunk32_vkDestroyShaderInstrumentationARM
#define thunk32_vkDestroyShaderModule umeshu_thunk32_vkDestroyShaderModule
#define thunk32_vkDestroySurfaceKHR umeshu_thunk32_vkDestroySurfaceKHR
#define thunk32_vkDestroySwapchainKHR umeshu_thunk32_vkDestroySwapchainKHR
#define thunk32_vkDestroyTensorARM umeshu_thunk32_vkDestroyTensorARM
#define thunk32_vkDestroyTensorViewARM umeshu_thunk32_vkDestroyTensorViewARM
#define thunk32_vkDestroyValidationCacheEXT umeshu_thunk32_vkDestroyValidationCacheEXT
#define thunk32_vkDestroyVideoSessionKHR umeshu_thunk32_vkDestroyVideoSessionKHR
#define thunk32_vkDestroyVideoSessionParametersKHR umeshu_thunk32_vkDestroyVideoSessionParametersKHR
#define thunk32_vkDeviceWaitIdle umeshu_thunk32_vkDeviceWaitIdle
#define thunk32_vkEndCommandBuffer umeshu_thunk32_vkEndCommandBuffer
#define thunk32_vkEnumerateDeviceExtensionProperties umeshu_thunk32_vkEnumerateDeviceExtensionProperties
#define thunk32_vkEnumerateDeviceLayerProperties umeshu_thunk32_vkEnumerateDeviceLayerProperties
#define thunk32_vkEnumerateInstanceExtensionProperties umeshu_thunk32_vkEnumerateInstanceExtensionProperties
#define thunk32_vkEnumerateInstanceVersion umeshu_thunk32_vkEnumerateInstanceVersion
#define thunk32_vkEnumeratePhysicalDeviceGroups umeshu_thunk32_vkEnumeratePhysicalDeviceGroups
#define thunk32_vkEnumeratePhysicalDeviceGroupsKHR umeshu_thunk32_vkEnumeratePhysicalDeviceGroupsKHR
#define thunk32_vkEnumeratePhysicalDeviceQueueFamilyPerformanceCountersByRegionARM umeshu_thunk32_vkEnumeratePhysicalDeviceQueueFamilyPerformanceCountersByRegionARM
#define thunk32_vkEnumeratePhysicalDeviceQueueFamilyPerformanceQueryCountersKHR umeshu_thunk32_vkEnumeratePhysicalDeviceQueueFamilyPerformanceQueryCountersKHR
#define thunk32_vkEnumeratePhysicalDeviceShaderInstrumentationMetricsARM umeshu_thunk32_vkEnumeratePhysicalDeviceShaderInstrumentationMetricsARM
#define thunk32_vkEnumeratePhysicalDevices umeshu_thunk32_vkEnumeratePhysicalDevices
#define thunk32_vkFlushMappedMemoryRanges umeshu_thunk32_vkFlushMappedMemoryRanges
#define thunk32_vkFreeCommandBuffers umeshu_thunk32_vkFreeCommandBuffers
#define thunk32_vkFreeDescriptorSets umeshu_thunk32_vkFreeDescriptorSets
#define thunk32_vkFreeMemory umeshu_thunk32_vkFreeMemory
#define thunk32_vkGetAccelerationStructureBuildSizesKHR umeshu_thunk32_vkGetAccelerationStructureBuildSizesKHR
#define thunk32_vkGetAccelerationStructureDeviceAddressKHR umeshu_thunk32_vkGetAccelerationStructureDeviceAddressKHR
#define thunk32_vkGetAccelerationStructureHandleNV umeshu_thunk32_vkGetAccelerationStructureHandleNV
#define thunk32_vkGetAccelerationStructureMemoryRequirementsNV umeshu_thunk32_vkGetAccelerationStructureMemoryRequirementsNV
#define thunk32_vkGetAccelerationStructureOpaqueCaptureDescriptorDataEXT umeshu_thunk32_vkGetAccelerationStructureOpaqueCaptureDescriptorDataEXT
#define thunk32_vkGetBufferDeviceAddress umeshu_thunk32_vkGetBufferDeviceAddress
#define thunk32_vkGetBufferDeviceAddressEXT umeshu_thunk32_vkGetBufferDeviceAddressEXT
#define thunk32_vkGetBufferDeviceAddressKHR umeshu_thunk32_vkGetBufferDeviceAddressKHR
#define thunk32_vkGetBufferMemoryRequirements umeshu_thunk32_vkGetBufferMemoryRequirements
#define thunk32_vkGetBufferMemoryRequirements2 umeshu_thunk32_vkGetBufferMemoryRequirements2
#define thunk32_vkGetBufferMemoryRequirements2KHR umeshu_thunk32_vkGetBufferMemoryRequirements2KHR
#define thunk32_vkGetBufferOpaqueCaptureAddress umeshu_thunk32_vkGetBufferOpaqueCaptureAddress
#define thunk32_vkGetBufferOpaqueCaptureAddressKHR umeshu_thunk32_vkGetBufferOpaqueCaptureAddressKHR
#define thunk32_vkGetBufferOpaqueCaptureDescriptorDataEXT umeshu_thunk32_vkGetBufferOpaqueCaptureDescriptorDataEXT
#define thunk32_vkGetCalibratedTimestampsEXT umeshu_thunk32_vkGetCalibratedTimestampsEXT
#define thunk32_vkGetCalibratedTimestampsKHR umeshu_thunk32_vkGetCalibratedTimestampsKHR
#define thunk32_vkGetClusterAccelerationStructureBuildSizesNV umeshu_thunk32_vkGetClusterAccelerationStructureBuildSizesNV
#define thunk32_vkGetDataGraphPipelineAvailablePropertiesARM umeshu_thunk32_vkGetDataGraphPipelineAvailablePropertiesARM
#define thunk32_vkGetDataGraphPipelinePropertiesARM umeshu_thunk32_vkGetDataGraphPipelinePropertiesARM
#define thunk32_vkGetDataGraphPipelineSessionBindPointRequirementsARM umeshu_thunk32_vkGetDataGraphPipelineSessionBindPointRequirementsARM
#define thunk32_vkGetDataGraphPipelineSessionMemoryRequirementsARM umeshu_thunk32_vkGetDataGraphPipelineSessionMemoryRequirementsARM
#define thunk32_vkGetDeferredOperationMaxConcurrencyKHR umeshu_thunk32_vkGetDeferredOperationMaxConcurrencyKHR
#define thunk32_vkGetDeferredOperationResultKHR umeshu_thunk32_vkGetDeferredOperationResultKHR
#define thunk32_vkGetDescriptorSetHostMappingVALVE umeshu_thunk32_vkGetDescriptorSetHostMappingVALVE
#define thunk32_vkGetDescriptorSetLayoutBindingOffsetEXT umeshu_thunk32_vkGetDescriptorSetLayoutBindingOffsetEXT
#define thunk32_vkGetDescriptorSetLayoutHostMappingInfoVALVE umeshu_thunk32_vkGetDescriptorSetLayoutHostMappingInfoVALVE
#define thunk32_vkGetDescriptorSetLayoutSizeEXT umeshu_thunk32_vkGetDescriptorSetLayoutSizeEXT
#define thunk32_vkGetDescriptorSetLayoutSupport umeshu_thunk32_vkGetDescriptorSetLayoutSupport
#define thunk32_vkGetDescriptorSetLayoutSupportKHR umeshu_thunk32_vkGetDescriptorSetLayoutSupportKHR
#define thunk32_vkGetDeviceAccelerationStructureCompatibilityKHR umeshu_thunk32_vkGetDeviceAccelerationStructureCompatibilityKHR
#define thunk32_vkGetDeviceBufferMemoryRequirements umeshu_thunk32_vkGetDeviceBufferMemoryRequirements
#define thunk32_vkGetDeviceBufferMemoryRequirementsKHR umeshu_thunk32_vkGetDeviceBufferMemoryRequirementsKHR
#define thunk32_vkGetDeviceCombinedImageSamplerIndexNVX umeshu_thunk32_vkGetDeviceCombinedImageSamplerIndexNVX
#define thunk32_vkGetDeviceFaultDebugInfoKHR umeshu_thunk32_vkGetDeviceFaultDebugInfoKHR
#define thunk32_vkGetDeviceFaultInfoEXT umeshu_thunk32_vkGetDeviceFaultInfoEXT
#define thunk32_vkGetDeviceFaultReportsKHR umeshu_thunk32_vkGetDeviceFaultReportsKHR
#define thunk32_vkGetDeviceGroupPeerMemoryFeatures umeshu_thunk32_vkGetDeviceGroupPeerMemoryFeatures
#define thunk32_vkGetDeviceGroupPeerMemoryFeaturesKHR umeshu_thunk32_vkGetDeviceGroupPeerMemoryFeaturesKHR
#define thunk32_vkGetDeviceGroupPresentCapabilitiesKHR umeshu_thunk32_vkGetDeviceGroupPresentCapabilitiesKHR
#define thunk32_vkGetDeviceGroupSurfacePresentModesKHR umeshu_thunk32_vkGetDeviceGroupSurfacePresentModesKHR
#define thunk32_vkGetDeviceImageMemoryRequirements umeshu_thunk32_vkGetDeviceImageMemoryRequirements
#define thunk32_vkGetDeviceImageMemoryRequirementsKHR umeshu_thunk32_vkGetDeviceImageMemoryRequirementsKHR
#define thunk32_vkGetDeviceImageSparseMemoryRequirements umeshu_thunk32_vkGetDeviceImageSparseMemoryRequirements
#define thunk32_vkGetDeviceImageSparseMemoryRequirementsKHR umeshu_thunk32_vkGetDeviceImageSparseMemoryRequirementsKHR
#define thunk32_vkGetDeviceImageSubresourceLayout umeshu_thunk32_vkGetDeviceImageSubresourceLayout
#define thunk32_vkGetDeviceImageSubresourceLayoutKHR umeshu_thunk32_vkGetDeviceImageSubresourceLayoutKHR
#define thunk32_vkGetDeviceMemoryCommitment umeshu_thunk32_vkGetDeviceMemoryCommitment
#define thunk32_vkGetDeviceMemoryOpaqueCaptureAddress umeshu_thunk32_vkGetDeviceMemoryOpaqueCaptureAddress
#define thunk32_vkGetDeviceMemoryOpaqueCaptureAddressKHR umeshu_thunk32_vkGetDeviceMemoryOpaqueCaptureAddressKHR
#define thunk32_vkGetDeviceMicromapCompatibilityEXT umeshu_thunk32_vkGetDeviceMicromapCompatibilityEXT
#define thunk32_vkGetDeviceQueue umeshu_thunk32_vkGetDeviceQueue
#define thunk32_vkGetDeviceQueue2 umeshu_thunk32_vkGetDeviceQueue2
#define thunk32_vkGetDeviceSubpassShadingMaxWorkgroupSizeHUAWEI umeshu_thunk32_vkGetDeviceSubpassShadingMaxWorkgroupSizeHUAWEI
#define thunk32_vkGetDeviceTensorMemoryRequirementsARM umeshu_thunk32_vkGetDeviceTensorMemoryRequirementsARM
#define thunk32_vkGetDynamicRenderingTilePropertiesQCOM umeshu_thunk32_vkGetDynamicRenderingTilePropertiesQCOM
#define thunk32_vkGetEncodedVideoSessionParametersKHR umeshu_thunk32_vkGetEncodedVideoSessionParametersKHR
#define thunk32_vkGetEventStatus umeshu_thunk32_vkGetEventStatus
#define thunk32_vkGetFenceStatus umeshu_thunk32_vkGetFenceStatus
#define thunk32_vkGetFenceWin32HandleKHR umeshu_thunk32_vkGetFenceWin32HandleKHR
#define thunk32_vkGetFramebufferTilePropertiesQCOM umeshu_thunk32_vkGetFramebufferTilePropertiesQCOM
#define thunk32_vkGetGeneratedCommandsMemoryRequirementsEXT umeshu_thunk32_vkGetGeneratedCommandsMemoryRequirementsEXT
#define thunk32_vkGetGeneratedCommandsMemoryRequirementsNV umeshu_thunk32_vkGetGeneratedCommandsMemoryRequirementsNV
#define thunk32_vkGetGpaDeviceClockInfoAMD umeshu_thunk32_vkGetGpaDeviceClockInfoAMD
#define thunk32_vkGetGpaSessionResultsAMD umeshu_thunk32_vkGetGpaSessionResultsAMD
#define thunk32_vkGetGpaSessionStatusAMD umeshu_thunk32_vkGetGpaSessionStatusAMD
#define thunk32_vkGetImageMemoryRequirements umeshu_thunk32_vkGetImageMemoryRequirements
#define thunk32_vkGetImageMemoryRequirements2 umeshu_thunk32_vkGetImageMemoryRequirements2
#define thunk32_vkGetImageMemoryRequirements2KHR umeshu_thunk32_vkGetImageMemoryRequirements2KHR
#define thunk32_vkGetImageOpaqueCaptureDataEXT umeshu_thunk32_vkGetImageOpaqueCaptureDataEXT
#define thunk32_vkGetImageOpaqueCaptureDescriptorDataEXT umeshu_thunk32_vkGetImageOpaqueCaptureDescriptorDataEXT
#define thunk32_vkGetImageSparseMemoryRequirements umeshu_thunk32_vkGetImageSparseMemoryRequirements
#define thunk32_vkGetImageSparseMemoryRequirements2 umeshu_thunk32_vkGetImageSparseMemoryRequirements2
#define thunk32_vkGetImageSparseMemoryRequirements2KHR umeshu_thunk32_vkGetImageSparseMemoryRequirements2KHR
#define thunk32_vkGetImageSubresourceLayout umeshu_thunk32_vkGetImageSubresourceLayout
#define thunk32_vkGetImageSubresourceLayout2 umeshu_thunk32_vkGetImageSubresourceLayout2
#define thunk32_vkGetImageSubresourceLayout2EXT umeshu_thunk32_vkGetImageSubresourceLayout2EXT
#define thunk32_vkGetImageSubresourceLayout2KHR umeshu_thunk32_vkGetImageSubresourceLayout2KHR
#define thunk32_vkGetImageViewAddressNVX umeshu_thunk32_vkGetImageViewAddressNVX
#define thunk32_vkGetImageViewHandle64NVX umeshu_thunk32_vkGetImageViewHandle64NVX
#define thunk32_vkGetImageViewHandleNVX umeshu_thunk32_vkGetImageViewHandleNVX
#define thunk32_vkGetImageViewOpaqueCaptureDescriptorDataEXT umeshu_thunk32_vkGetImageViewOpaqueCaptureDescriptorDataEXT
#define thunk32_vkGetLatencyTimingsLegacyNV umeshu_thunk32_vkGetLatencyTimingsLegacyNV
#define thunk32_vkGetLatencyTimingsNV umeshu_thunk32_vkGetLatencyTimingsNV
#define thunk32_vkGetMemoryHostPointerPropertiesEXT umeshu_thunk32_vkGetMemoryHostPointerPropertiesEXT
#define thunk32_vkGetMemoryWin32HandleKHR umeshu_thunk32_vkGetMemoryWin32HandleKHR
#define thunk32_vkGetMemoryWin32HandlePropertiesKHR umeshu_thunk32_vkGetMemoryWin32HandlePropertiesKHR
#define thunk32_vkGetMicromapBuildSizesEXT umeshu_thunk32_vkGetMicromapBuildSizesEXT
#define thunk32_vkGetPartitionedAccelerationStructuresBuildSizesNV umeshu_thunk32_vkGetPartitionedAccelerationStructuresBuildSizesNV
#define thunk32_vkGetPastPresentationTimingEXT umeshu_thunk32_vkGetPastPresentationTimingEXT
#define thunk32_vkGetPerformanceParameterINTEL umeshu_thunk32_vkGetPerformanceParameterINTEL
#define thunk32_vkGetPhysicalDeviceCalibrateableTimeDomainsEXT umeshu_thunk32_vkGetPhysicalDeviceCalibrateableTimeDomainsEXT
#define thunk32_vkGetPhysicalDeviceCalibrateableTimeDomainsKHR umeshu_thunk32_vkGetPhysicalDeviceCalibrateableTimeDomainsKHR
#define thunk32_vkGetPhysicalDeviceCooperativeMatrixFlexibleDimensionsPropertiesNV umeshu_thunk32_vkGetPhysicalDeviceCooperativeMatrixFlexibleDimensionsPropertiesNV
#define thunk32_vkGetPhysicalDeviceCooperativeMatrixProperties2EXT umeshu_thunk32_vkGetPhysicalDeviceCooperativeMatrixProperties2EXT
#define thunk32_vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR umeshu_thunk32_vkGetPhysicalDeviceCooperativeMatrixPropertiesKHR
#define thunk32_vkGetPhysicalDeviceCooperativeMatrixPropertiesNV umeshu_thunk32_vkGetPhysicalDeviceCooperativeMatrixPropertiesNV
#define thunk32_vkGetPhysicalDeviceCooperativeVectorPropertiesEXT umeshu_thunk32_vkGetPhysicalDeviceCooperativeVectorPropertiesEXT
#define thunk32_vkGetPhysicalDeviceCooperativeVectorPropertiesNV umeshu_thunk32_vkGetPhysicalDeviceCooperativeVectorPropertiesNV
#define thunk32_vkGetPhysicalDeviceDescriptorSizeEXT umeshu_thunk32_vkGetPhysicalDeviceDescriptorSizeEXT
#define thunk32_vkGetPhysicalDeviceExternalBufferProperties umeshu_thunk32_vkGetPhysicalDeviceExternalBufferProperties
#define thunk32_vkGetPhysicalDeviceExternalBufferPropertiesKHR umeshu_thunk32_vkGetPhysicalDeviceExternalBufferPropertiesKHR
#define thunk32_vkGetPhysicalDeviceExternalFenceProperties umeshu_thunk32_vkGetPhysicalDeviceExternalFenceProperties
#define thunk32_vkGetPhysicalDeviceExternalFencePropertiesKHR umeshu_thunk32_vkGetPhysicalDeviceExternalFencePropertiesKHR
#define thunk32_vkGetPhysicalDeviceExternalSemaphoreProperties umeshu_thunk32_vkGetPhysicalDeviceExternalSemaphoreProperties
#define thunk32_vkGetPhysicalDeviceExternalSemaphorePropertiesKHR umeshu_thunk32_vkGetPhysicalDeviceExternalSemaphorePropertiesKHR
#define thunk32_vkGetPhysicalDeviceExternalTensorPropertiesARM umeshu_thunk32_vkGetPhysicalDeviceExternalTensorPropertiesARM
#define thunk32_vkGetPhysicalDeviceFeatures umeshu_thunk32_vkGetPhysicalDeviceFeatures
#define thunk32_vkGetPhysicalDeviceFeatures2 umeshu_thunk32_vkGetPhysicalDeviceFeatures2
#define thunk32_vkGetPhysicalDeviceFeatures2KHR umeshu_thunk32_vkGetPhysicalDeviceFeatures2KHR
#define thunk32_vkGetPhysicalDeviceFormatProperties umeshu_thunk32_vkGetPhysicalDeviceFormatProperties
#define thunk32_vkGetPhysicalDeviceFormatProperties2 umeshu_thunk32_vkGetPhysicalDeviceFormatProperties2
#define thunk32_vkGetPhysicalDeviceFormatProperties2KHR umeshu_thunk32_vkGetPhysicalDeviceFormatProperties2KHR
#define thunk32_vkGetPhysicalDeviceFragmentShadingRatesKHR umeshu_thunk32_vkGetPhysicalDeviceFragmentShadingRatesKHR
#define thunk32_vkGetPhysicalDeviceImageFormatProperties umeshu_thunk32_vkGetPhysicalDeviceImageFormatProperties
#define thunk32_vkGetPhysicalDeviceImageFormatProperties2 umeshu_thunk32_vkGetPhysicalDeviceImageFormatProperties2
#define thunk32_vkGetPhysicalDeviceImageFormatProperties2KHR umeshu_thunk32_vkGetPhysicalDeviceImageFormatProperties2KHR
#define thunk32_vkGetPhysicalDeviceMemoryProperties umeshu_thunk32_vkGetPhysicalDeviceMemoryProperties
#define thunk32_vkGetPhysicalDeviceMemoryProperties2 umeshu_thunk32_vkGetPhysicalDeviceMemoryProperties2
#define thunk32_vkGetPhysicalDeviceMemoryProperties2KHR umeshu_thunk32_vkGetPhysicalDeviceMemoryProperties2KHR
#define thunk32_vkGetPhysicalDeviceMultisamplePropertiesEXT umeshu_thunk32_vkGetPhysicalDeviceMultisamplePropertiesEXT
#define thunk32_vkGetPhysicalDeviceOpticalFlowImageFormatsNV umeshu_thunk32_vkGetPhysicalDeviceOpticalFlowImageFormatsNV
#define thunk32_vkGetPhysicalDevicePresentRectanglesKHR umeshu_thunk32_vkGetPhysicalDevicePresentRectanglesKHR
#define thunk32_vkGetPhysicalDeviceProperties umeshu_thunk32_vkGetPhysicalDeviceProperties
#define thunk32_vkGetPhysicalDeviceProperties2 umeshu_thunk32_vkGetPhysicalDeviceProperties2
#define thunk32_vkGetPhysicalDeviceProperties2KHR umeshu_thunk32_vkGetPhysicalDeviceProperties2KHR
#define thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphEngineOperationPropertiesARM umeshu_thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphEngineOperationPropertiesARM
#define thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphOpticalFlowImageFormatsARM umeshu_thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphOpticalFlowImageFormatsARM
#define thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphProcessingEnginePropertiesARM umeshu_thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphProcessingEnginePropertiesARM
#define thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphPropertiesARM umeshu_thunk32_vkGetPhysicalDeviceQueueFamilyDataGraphPropertiesARM
#define thunk32_vkGetPhysicalDeviceQueueFamilyPerformanceQueryPassesKHR umeshu_thunk32_vkGetPhysicalDeviceQueueFamilyPerformanceQueryPassesKHR
#define thunk32_vkGetPhysicalDeviceQueueFamilyProperties umeshu_thunk32_vkGetPhysicalDeviceQueueFamilyProperties
#define thunk32_vkGetPhysicalDeviceQueueFamilyProperties2 umeshu_thunk32_vkGetPhysicalDeviceQueueFamilyProperties2
#define thunk32_vkGetPhysicalDeviceQueueFamilyProperties2KHR umeshu_thunk32_vkGetPhysicalDeviceQueueFamilyProperties2KHR
#define thunk32_vkGetPhysicalDeviceSparseImageFormatProperties umeshu_thunk32_vkGetPhysicalDeviceSparseImageFormatProperties
#define thunk32_vkGetPhysicalDeviceSparseImageFormatProperties2 umeshu_thunk32_vkGetPhysicalDeviceSparseImageFormatProperties2
#define thunk32_vkGetPhysicalDeviceSparseImageFormatProperties2KHR umeshu_thunk32_vkGetPhysicalDeviceSparseImageFormatProperties2KHR
#define thunk32_vkGetPhysicalDeviceSupportedFramebufferMixedSamplesCombinationsNV umeshu_thunk32_vkGetPhysicalDeviceSupportedFramebufferMixedSamplesCombinationsNV
#define thunk32_vkGetPhysicalDeviceSurfaceCapabilities2KHR umeshu_thunk32_vkGetPhysicalDeviceSurfaceCapabilities2KHR
#define thunk32_vkGetPhysicalDeviceSurfaceCapabilitiesKHR umeshu_thunk32_vkGetPhysicalDeviceSurfaceCapabilitiesKHR
#define thunk32_vkGetPhysicalDeviceSurfaceFormats2KHR umeshu_thunk32_vkGetPhysicalDeviceSurfaceFormats2KHR
#define thunk32_vkGetPhysicalDeviceSurfaceFormatsKHR umeshu_thunk32_vkGetPhysicalDeviceSurfaceFormatsKHR
#define thunk32_vkGetPhysicalDeviceSurfacePresentModesKHR umeshu_thunk32_vkGetPhysicalDeviceSurfacePresentModesKHR
#define thunk32_vkGetPhysicalDeviceSurfaceSupportKHR umeshu_thunk32_vkGetPhysicalDeviceSurfaceSupportKHR
#define thunk32_vkGetPhysicalDeviceToolProperties umeshu_thunk32_vkGetPhysicalDeviceToolProperties
#define thunk32_vkGetPhysicalDeviceToolPropertiesEXT umeshu_thunk32_vkGetPhysicalDeviceToolPropertiesEXT
#define thunk32_vkGetPhysicalDeviceVideoCapabilitiesKHR umeshu_thunk32_vkGetPhysicalDeviceVideoCapabilitiesKHR
#define thunk32_vkGetPhysicalDeviceVideoEncodeQualityLevelPropertiesKHR umeshu_thunk32_vkGetPhysicalDeviceVideoEncodeQualityLevelPropertiesKHR
#define thunk32_vkGetPhysicalDeviceVideoFormatPropertiesKHR umeshu_thunk32_vkGetPhysicalDeviceVideoFormatPropertiesKHR
#define thunk32_vkGetPhysicalDeviceWin32PresentationSupportKHR umeshu_thunk32_vkGetPhysicalDeviceWin32PresentationSupportKHR
#define thunk32_vkGetPipelineBinaryDataKHR umeshu_thunk32_vkGetPipelineBinaryDataKHR
#define thunk32_vkGetPipelineCacheData umeshu_thunk32_vkGetPipelineCacheData
#define thunk32_vkGetPipelineExecutableInternalRepresentationsKHR umeshu_thunk32_vkGetPipelineExecutableInternalRepresentationsKHR
#define thunk32_vkGetPipelineExecutablePropertiesKHR umeshu_thunk32_vkGetPipelineExecutablePropertiesKHR
#define thunk32_vkGetPipelineExecutableStatisticsKHR umeshu_thunk32_vkGetPipelineExecutableStatisticsKHR
#define thunk32_vkGetPipelineIndirectDeviceAddressNV umeshu_thunk32_vkGetPipelineIndirectDeviceAddressNV
#define thunk32_vkGetPipelineIndirectMemoryRequirementsNV umeshu_thunk32_vkGetPipelineIndirectMemoryRequirementsNV
#define thunk32_vkGetPipelineKeyKHR umeshu_thunk32_vkGetPipelineKeyKHR
#define thunk32_vkGetPipelinePropertiesEXT umeshu_thunk32_vkGetPipelinePropertiesEXT
#define thunk32_vkGetPrivateData umeshu_thunk32_vkGetPrivateData
#define thunk32_vkGetPrivateDataEXT umeshu_thunk32_vkGetPrivateDataEXT
#define thunk32_vkGetQueryPoolResults umeshu_thunk32_vkGetQueryPoolResults
#define thunk32_vkGetQueueCheckpointData2NV umeshu_thunk32_vkGetQueueCheckpointData2NV
#define thunk32_vkGetQueueCheckpointDataNV umeshu_thunk32_vkGetQueueCheckpointDataNV
#define thunk32_vkGetRayTracingCaptureReplayShaderGroupHandlesKHR umeshu_thunk32_vkGetRayTracingCaptureReplayShaderGroupHandlesKHR
#define thunk32_vkGetRayTracingShaderGroupHandlesKHR umeshu_thunk32_vkGetRayTracingShaderGroupHandlesKHR
#define thunk32_vkGetRayTracingShaderGroupHandlesNV umeshu_thunk32_vkGetRayTracingShaderGroupHandlesNV
#define thunk32_vkGetRayTracingShaderGroupStackSizeKHR umeshu_thunk32_vkGetRayTracingShaderGroupStackSizeKHR
#define thunk32_vkGetRenderAreaGranularity umeshu_thunk32_vkGetRenderAreaGranularity
#define thunk32_vkGetRenderingAreaGranularity umeshu_thunk32_vkGetRenderingAreaGranularity
#define thunk32_vkGetRenderingAreaGranularityKHR umeshu_thunk32_vkGetRenderingAreaGranularityKHR
#define thunk32_vkGetSamplerOpaqueCaptureDescriptorDataEXT umeshu_thunk32_vkGetSamplerOpaqueCaptureDescriptorDataEXT
#define thunk32_vkGetSemaphoreCounterValue umeshu_thunk32_vkGetSemaphoreCounterValue
#define thunk32_vkGetSemaphoreCounterValueKHR umeshu_thunk32_vkGetSemaphoreCounterValueKHR
#define thunk32_vkGetSemaphoreWin32HandleKHR umeshu_thunk32_vkGetSemaphoreWin32HandleKHR
#define thunk32_vkGetShaderBinaryDataEXT umeshu_thunk32_vkGetShaderBinaryDataEXT
#define thunk32_vkGetShaderInfoAMD umeshu_thunk32_vkGetShaderInfoAMD
#define thunk32_vkGetShaderInstrumentationValuesARM umeshu_thunk32_vkGetShaderInstrumentationValuesARM
#define thunk32_vkGetShaderModuleCreateInfoIdentifierEXT umeshu_thunk32_vkGetShaderModuleCreateInfoIdentifierEXT
#define thunk32_vkGetShaderModuleIdentifierEXT umeshu_thunk32_vkGetShaderModuleIdentifierEXT
#define thunk32_vkGetSleepStatusLegacyNV umeshu_thunk32_vkGetSleepStatusLegacyNV
#define thunk32_vkGetSwapchainImagesKHR umeshu_thunk32_vkGetSwapchainImagesKHR
#define thunk32_vkGetSwapchainTimeDomainPropertiesEXT umeshu_thunk32_vkGetSwapchainTimeDomainPropertiesEXT
#define thunk32_vkGetSwapchainTimingPropertiesEXT umeshu_thunk32_vkGetSwapchainTimingPropertiesEXT
#define thunk32_vkGetTensorMemoryRequirementsARM umeshu_thunk32_vkGetTensorMemoryRequirementsARM
#define thunk32_vkGetTensorOpaqueCaptureDataARM umeshu_thunk32_vkGetTensorOpaqueCaptureDataARM
#define thunk32_vkGetTensorOpaqueCaptureDescriptorDataARM umeshu_thunk32_vkGetTensorOpaqueCaptureDescriptorDataARM
#define thunk32_vkGetTensorViewOpaqueCaptureDescriptorDataARM umeshu_thunk32_vkGetTensorViewOpaqueCaptureDescriptorDataARM
#define thunk32_vkGetValidationCacheDataEXT umeshu_thunk32_vkGetValidationCacheDataEXT
#define thunk32_vkGetVideoSessionMemoryRequirementsKHR umeshu_thunk32_vkGetVideoSessionMemoryRequirementsKHR
#define thunk32_vkImportFenceWin32HandleKHR umeshu_thunk32_vkImportFenceWin32HandleKHR
#define thunk32_vkImportSemaphoreWin32HandleKHR umeshu_thunk32_vkImportSemaphoreWin32HandleKHR
#define thunk32_vkInitializePerformanceApiINTEL umeshu_thunk32_vkInitializePerformanceApiINTEL
#define thunk32_vkInvalidateMappedMemoryRanges umeshu_thunk32_vkInvalidateMappedMemoryRanges
#define thunk32_vkLatencySleepLegacyNV umeshu_thunk32_vkLatencySleepLegacyNV
#define thunk32_vkLatencySleepNV umeshu_thunk32_vkLatencySleepNV
#define thunk32_vkMapMemory umeshu_thunk32_vkMapMemory
#define thunk32_vkMapMemory2 umeshu_thunk32_vkMapMemory2
#define thunk32_vkMapMemory2KHR umeshu_thunk32_vkMapMemory2KHR
#define thunk32_vkMergePipelineCaches umeshu_thunk32_vkMergePipelineCaches
#define thunk32_vkMergeValidationCachesEXT umeshu_thunk32_vkMergeValidationCachesEXT
#define thunk32_vkQueueBeginDebugUtilsLabelEXT umeshu_thunk32_vkQueueBeginDebugUtilsLabelEXT
#define thunk32_vkQueueBindSparse umeshu_thunk32_vkQueueBindSparse
#define thunk32_vkQueueEndDebugUtilsLabelEXT umeshu_thunk32_vkQueueEndDebugUtilsLabelEXT
#define thunk32_vkQueueInsertDebugUtilsLabelEXT umeshu_thunk32_vkQueueInsertDebugUtilsLabelEXT
#define thunk32_vkQueueNotifyOutOfBandLegacyNV umeshu_thunk32_vkQueueNotifyOutOfBandLegacyNV
#define thunk32_vkQueueNotifyOutOfBandNV umeshu_thunk32_vkQueueNotifyOutOfBandNV
#define thunk32_vkQueuePresentKHR umeshu_thunk32_vkQueuePresentKHR
#define thunk32_vkQueueSetPerfHintQCOM umeshu_thunk32_vkQueueSetPerfHintQCOM
#define thunk32_vkQueueSetPerformanceConfigurationINTEL umeshu_thunk32_vkQueueSetPerformanceConfigurationINTEL
#define thunk32_vkQueueSubmit umeshu_thunk32_vkQueueSubmit
#define thunk32_vkQueueSubmit2 umeshu_thunk32_vkQueueSubmit2
#define thunk32_vkQueueSubmit2KHR umeshu_thunk32_vkQueueSubmit2KHR
#define thunk32_vkQueueWaitIdle umeshu_thunk32_vkQueueWaitIdle
#define thunk32_vkRegisterCustomBorderColorEXT umeshu_thunk32_vkRegisterCustomBorderColorEXT
#define thunk32_vkReleaseCapturedPipelineDataKHR umeshu_thunk32_vkReleaseCapturedPipelineDataKHR
#define thunk32_vkReleasePerformanceConfigurationINTEL umeshu_thunk32_vkReleasePerformanceConfigurationINTEL
#define thunk32_vkReleaseProfilingLockKHR umeshu_thunk32_vkReleaseProfilingLockKHR
#define thunk32_vkReleaseSwapchainImagesEXT umeshu_thunk32_vkReleaseSwapchainImagesEXT
#define thunk32_vkReleaseSwapchainImagesKHR umeshu_thunk32_vkReleaseSwapchainImagesKHR
#define thunk32_vkResetCommandBuffer umeshu_thunk32_vkResetCommandBuffer
#define thunk32_vkResetCommandPool umeshu_thunk32_vkResetCommandPool
#define thunk32_vkResetDescriptorPool umeshu_thunk32_vkResetDescriptorPool
#define thunk32_vkResetEvent umeshu_thunk32_vkResetEvent
#define thunk32_vkResetFences umeshu_thunk32_vkResetFences
#define thunk32_vkResetGpaSessionAMD umeshu_thunk32_vkResetGpaSessionAMD
#define thunk32_vkResetQueryPool umeshu_thunk32_vkResetQueryPool
#define thunk32_vkResetQueryPoolEXT umeshu_thunk32_vkResetQueryPoolEXT
#define thunk32_vkSetDebugUtilsObjectNameEXT umeshu_thunk32_vkSetDebugUtilsObjectNameEXT
#define thunk32_vkSetDebugUtilsObjectTagEXT umeshu_thunk32_vkSetDebugUtilsObjectTagEXT
#define thunk32_vkSetDeviceMemoryPriorityEXT umeshu_thunk32_vkSetDeviceMemoryPriorityEXT
#define thunk32_vkSetEvent umeshu_thunk32_vkSetEvent
#define thunk32_vkSetGpaDeviceClockModeAMD umeshu_thunk32_vkSetGpaDeviceClockModeAMD
#define thunk32_vkSetHdrMetadataEXT umeshu_thunk32_vkSetHdrMetadataEXT
#define thunk32_vkSetLatencyMarkerLegacyNV umeshu_thunk32_vkSetLatencyMarkerLegacyNV
#define thunk32_vkSetLatencyMarkerNV umeshu_thunk32_vkSetLatencyMarkerNV
#define thunk32_vkSetLatencySleepModeLegacyNV umeshu_thunk32_vkSetLatencySleepModeLegacyNV
#define thunk32_vkSetLatencySleepModeNV umeshu_thunk32_vkSetLatencySleepModeNV
#define thunk32_vkSetPrivateData umeshu_thunk32_vkSetPrivateData
#define thunk32_vkSetPrivateDataEXT umeshu_thunk32_vkSetPrivateDataEXT
#define thunk32_vkSetSwapchainPresentTimingQueueSizeEXT umeshu_thunk32_vkSetSwapchainPresentTimingQueueSizeEXT
#define thunk32_vkShutdownLatencyDeviceLegacyNV umeshu_thunk32_vkShutdownLatencyDeviceLegacyNV
#define thunk32_vkSignalSemaphore umeshu_thunk32_vkSignalSemaphore
#define thunk32_vkSignalSemaphoreKHR umeshu_thunk32_vkSignalSemaphoreKHR
#define thunk32_vkSubmitDebugUtilsMessageEXT umeshu_thunk32_vkSubmitDebugUtilsMessageEXT
#define thunk32_vkTransitionImageLayout umeshu_thunk32_vkTransitionImageLayout
#define thunk32_vkTransitionImageLayoutEXT umeshu_thunk32_vkTransitionImageLayoutEXT
#define thunk32_vkTrimCommandPool umeshu_thunk32_vkTrimCommandPool
#define thunk32_vkTrimCommandPoolKHR umeshu_thunk32_vkTrimCommandPoolKHR
#define thunk32_vkUninitializePerformanceApiINTEL umeshu_thunk32_vkUninitializePerformanceApiINTEL
#define thunk32_vkUnmapMemory umeshu_thunk32_vkUnmapMemory
#define thunk32_vkUnmapMemory2 umeshu_thunk32_vkUnmapMemory2
#define thunk32_vkUnmapMemory2KHR umeshu_thunk32_vkUnmapMemory2KHR
#define thunk32_vkUnregisterCustomBorderColorEXT umeshu_thunk32_vkUnregisterCustomBorderColorEXT
#define thunk32_vkUpdateDescriptorSetWithTemplateKHR umeshu_thunk32_vkUpdateDescriptorSetWithTemplateKHR
#define thunk32_vkUpdateIndirectExecutionSetPipelineEXT umeshu_thunk32_vkUpdateIndirectExecutionSetPipelineEXT
#define thunk32_vkUpdateIndirectExecutionSetShaderEXT umeshu_thunk32_vkUpdateIndirectExecutionSetShaderEXT
#define thunk32_vkUpdateVideoSessionParametersKHR umeshu_thunk32_vkUpdateVideoSessionParametersKHR
#define thunk32_vkWaitForFences umeshu_thunk32_vkWaitForFences
#define thunk32_vkWaitForPresent2KHR umeshu_thunk32_vkWaitForPresent2KHR
#define thunk32_vkWaitForPresentKHR umeshu_thunk32_vkWaitForPresentKHR
#define thunk32_vkWaitSemaphores umeshu_thunk32_vkWaitSemaphores
#define thunk32_vkWaitSemaphoresKHR umeshu_thunk32_vkWaitSemaphoresKHR
#define thunk32_vkWriteAccelerationStructuresPropertiesKHR umeshu_thunk32_vkWriteAccelerationStructuresPropertiesKHR
#define thunk32_vkWriteMicromapsPropertiesEXT umeshu_thunk32_vkWriteMicromapsPropertiesEXT

#endif /* _WIN64 */

#endif /* UMESHU_WINEVULKAN_WOW64_END_H */
