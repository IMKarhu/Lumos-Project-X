#include "device.h"
#include "types.h"
#include "memory/arenascope.h"
#include "../windowing/window.h"
#include "swapchain.h"
#include "buffer.h"
#include "errorcheck.h"
#include "engine/logging.h"

#include <cstring>
#include <format>
#include <array>
#include <algorithm>
#include <span>

namespace Lumos
{
    static constexpr std::array validationlayers = {
        "VK_LAYER_KHRONOS_validation"
    };

    static constexpr std::array deviceExtensions = {
        VK_KHR_SWAPCHAIN_EXTENSION_NAME,
        VK_KHR_SYNCHRONIZATION_2_EXTENSION_NAME,
        VK_KHR_DYNAMIC_RENDERING_EXTENSION_NAME,
        VK_KHR_SWAPCHAIN_MUTABLE_FORMAT_EXTENSION_NAME
    };

    static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(
            VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
            VkDebugUtilsMessageTypeFlagsEXT messageType,
            const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
            void* pUserData) {

        ConsoleLogger logger;
        LogLevel level;
        switch(messageSeverity)
        {
            case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
                level = LogLevel::Error;
                break;
            case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
                level = LogLevel::Warning;
                break;
            case VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT:
            case VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT:
            default:
                level = LogLevel::Info;
        }
        // pMessageIdName is optional and may be null; formatting a null char* is undefined behaviour
        const char* idname = pCallbackData->pMessageIdName ? pCallbackData->pMessageIdName : "<no id>";
        const char* text = pCallbackData->pMessage ? pCallbackData->pMessage : "";
        std::string message = std::format("{}, {}, {}", pCallbackData->messageIdNumber, idname, text);
        LS_LOG(logger, level, message);

        return VK_FALSE;
    }


    void populateDebugMessengerCreateInfo(VkDebugUtilsMessengerCreateInfoEXT& createinfo)
    {
        createinfo = {
            .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
            /*VK_DEBUG_UTILS_MESSAGE_SEVERITY_INFO_BIT_EXT This could be useful for debugging? see docs for more information. */
            .messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_VERBOSE_BIT_EXT
                | VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT
                | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
            .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT
                | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT
                | VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
            .pfnUserCallback = debugCallback,
            .pUserData = nullptr
        };
    }

    VkResult debugUtilsMessenger(VkInstance instance,
                                        const VkDebugUtilsMessengerCreateInfoEXT* pcreateinfo,
                                        const VkAllocationCallbacks* pallocator,
                                        VkDebugUtilsMessengerEXT* pdebugmessenger)
    {
        auto func = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");
        if (func != nullptr)
        {
            return func(instance, pcreateinfo, pallocator, pdebugmessenger);
        }
        else
        {
            return VK_ERROR_EXTENSION_NOT_PRESENT;
        }
    }

    void destroyDebugUtilsMessenger(VkInstance instance,
                                           VkDebugUtilsMessengerEXT debugmessenger,
                                           const VkAllocationCallbacks* pallocator)
    {
        auto func = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");
        if (func != nullptr)
        {
            func(instance, debugmessenger, pallocator);
        }
    }

    static bool createSurface(Device& device, Window& window)
    {
        return VkCheck(glfwCreateWindowSurface(device.m_instance, window.m_window, nullptr, &device.m_surface));
    }


    static bool createDebugMessenger(Device& device)
    {
        VkDebugUtilsMessengerCreateInfoEXT debuginfo{};
        populateDebugMessengerCreateInfo(debuginfo);
        return VkCheck(debugUtilsMessenger(device.m_instance, &debuginfo, nullptr, &device.m_debugmessenger));
    }


    static bool createInstance(Device& device, const RendererConfig& config, Allocators::Arena& scratch)
    {
        VkApplicationInfo appinfo {
            .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
            .pApplicationName = config.name,
            .applicationVersion = VK_MAKE_VERSION(1, 0, 0),
            .pEngineName = "Lumos",
            .engineVersion = VK_MAKE_VERSION(1, 0, 0),
            .apiVersion = VK_API_VERSION_1_4
        };

        VkInstanceCreateInfo instanceinfo {
            .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
            .pApplicationInfo = &appinfo
        };
        const std::span<const char* const> required = requiredInstanceExtensions();

        std::span<const char*> extensions = scratch.array<const char*>(required.size() + 1);
        if (extensions.empty()) {
            return false;
        }
        std::ranges::copy(required, extensions.begin());
        u32 count = static_cast<u32>(required.size());
        if (config.validationlayers) {
            extensions[count++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
        }
        instanceinfo.enabledExtensionCount = count;
        instanceinfo.ppEnabledExtensionNames = extensions.data();
        VkDebugUtilsMessengerCreateInfoEXT debuginfo{};
        if (config.validationlayers) {
            instanceinfo.enabledLayerCount = static_cast<u32>(validationlayers.size());
            instanceinfo.ppEnabledLayerNames = validationlayers.data();
            populateDebugMessengerCreateInfo(debuginfo);
            instanceinfo.pNext = (VkDebugUtilsMessengerCreateInfoEXT*)&debuginfo;
        }
        else
        {
            instanceinfo.enabledLayerCount = 0;
            instanceinfo.pNext = nullptr;
        }

        return VkCheck(vkCreateInstance(&instanceinfo, nullptr, &device.m_instance));
    }

    static bool findQueueFamilies(Device& device, VkPhysicalDevice pdevice, Allocators::Arena& scratch)
    {
        u32 count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pdevice, &count, nullptr);
        std::span<VkQueueFamilyProperties> families = scratch.array<VkQueueFamilyProperties>(count);
        vkGetPhysicalDeviceQueueFamilyProperties(pdevice, &count, families.data());

        bool gfound = false;
        bool pfound = false;
        for (u32 i = 0; i < count; ++i) {
            if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                device.m_graphicsfamily = i;
                device.m_timestampvalidbits = families[i].timestampValidBits;
                gfound = true;
            }

            VkBool32 presentSupport = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(pdevice, i, device.m_surface, &presentSupport);

            if (presentSupport) {
                device.m_presentfamily = i;
                pfound = true;
            }

            if (gfound && pfound) {
                return true;
            }
        }
        return false;
    }

    static bool supportsExtensions(VkPhysicalDevice pdevice, Allocators::Arena& scratch)
    {
        u32 count = 0;
        vkEnumerateDeviceExtensionProperties(pdevice, nullptr, &count, nullptr);
        std::span<VkExtensionProperties> available = scratch.array<VkExtensionProperties>(count);
        vkEnumerateDeviceExtensionProperties(pdevice, nullptr, &count, available.data());

        for (const char* required: deviceExtensions) {
            bool found = false;
            for (const auto& extension : available) {
                if (std::strcmp(required, extension.extensionName) == 0) {
                    found = true;
                    break;
                }
            }

            if (!found) {
                return false;
            }
        }
        return true;
    }

    static bool supportsSurface(VkPhysicalDevice pdevice, VkSurfaceKHR surface)
    {
        u32 formatcount = 0;
        u32 modecount = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(pdevice, surface, &formatcount, nullptr);
        vkGetPhysicalDeviceSurfacePresentModesKHR(pdevice, surface, &modecount, nullptr);

        return formatcount > 0 && modecount > 0;
    }

    static bool findMemType(const Device& device, u32 typefilter, VkMemoryPropertyFlags flags, u32& memtype)
    {
        for (u32 i = 0; i < device.m_memstats.typecount; ++i) {
            const bool allowed = typefilter & (1u << i);
            if (allowed && (device.m_memstats.types[i].flags & flags) == flags) {
                memtype = i;
                return true;
            }
        }
        return false;
    }

    static bool pickPhysicalDevice(Device& device, Allocators::Arena& scratch)
    {
        u32 count = 0;
        vkEnumeratePhysicalDevices(device.m_instance, &count, nullptr);
        std::span<VkPhysicalDevice> pdevices = scratch.array<VkPhysicalDevice>(count);
        VkCheck(vkEnumeratePhysicalDevices(device.m_instance, &count, pdevices.data()));
        for (const auto& pdevice : pdevices) {
            u32 gfamily = 0;
            u32 pfamily = 0;
            if (!findQueueFamilies(device, pdevice, scratch)) {
                continue;
            }

            if (!supportsExtensions(pdevice, scratch)) {
                continue;
            }

            if (!supportsSurface(pdevice, device.m_surface)) {
                continue;
            }

            VkPhysicalDeviceFeatures features;
            vkGetPhysicalDeviceFeatures(pdevice, &features);
            if (!features.samplerAnisotropy) {
                continue;
            }

            device.m_phandle = pdevice;
            vkGetPhysicalDeviceProperties(pdevice, &device.m_properties);
            return true;
        }

        ConsoleLogger logger;
        LS_LOG_ERROR(logger, "no suitable GPU found");
        return false;
    }

    static bool createLogicalDevice(Device& device)
    {
        const f32 priority = 1.0f;
        const std::array queinfos {
            VkDeviceQueueCreateInfo {
                .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                .queueFamilyIndex = device.m_graphicsfamily,
                .queueCount = 1,
                .pQueuePriorities = &priority
            },
            VkDeviceQueueCreateInfo {
                .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                .queueFamilyIndex = device.m_presentfamily,
                .queueCount = 1,
                .pQueuePriorities = &priority
            }
        };
        const u32 quecount = device.m_graphicsfamily == device.m_presentfamily ? 1 : 2;

        VkPhysicalDeviceVulkan11Features features11 {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
            .shaderDrawParameters = VK_TRUE,
        };

        VkPhysicalDeviceVulkan12Features features12 {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
            .pNext = &features11,
            .descriptorIndexing = VK_TRUE,
            .shaderSampledImageArrayNonUniformIndexing = VK_TRUE,
            .descriptorBindingSampledImageUpdateAfterBind = VK_TRUE,
            .descriptorBindingPartiallyBound = VK_TRUE,
            .runtimeDescriptorArray = VK_TRUE,
            .hostQueryReset = VK_TRUE,
            .bufferDeviceAddress = VK_TRUE
        };

        VkPhysicalDeviceSynchronization2Features sync2features {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SYNCHRONIZATION_2_FEATURES,
            .pNext = &features12,
            .synchronization2 = VK_TRUE
        };

        VkPhysicalDeviceDynamicRenderingFeaturesKHR dynamicrenderfeature {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DYNAMIC_RENDERING_FEATURES_KHR,
            .pNext = &sync2features,
            .dynamicRendering = VK_TRUE
        };

        VkPhysicalDeviceFeatures2 features2 {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
            .pNext = &dynamicrenderfeature,
            .features = {
                .samplerAnisotropy = VK_TRUE
            }
        };

        VkDeviceCreateInfo deviceinfo {
            .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
            .pNext = &features2,
            .queueCreateInfoCount = quecount,
            .pQueueCreateInfos = queinfos.data(),
            .enabledLayerCount = 0,
            .enabledExtensionCount = static_cast<u32>(deviceExtensions.size()),
            .ppEnabledExtensionNames = deviceExtensions.data(),
        };

        if (!VkCheck(vkCreateDevice(device.m_phandle, &deviceinfo, nullptr, &device.m_handle))) {
            return false;
        }
        vkGetDeviceQueue(device.m_handle, device.m_graphicsfamily, 0, &device.m_graphicsqueue);
        vkGetDeviceQueue(device.m_handle, device.m_presentfamily, 0, &device.m_presentqueue);
        return true;
    }

    static void initMemoryStats(Device& device)
    {
        VkPhysicalDeviceMemoryProperties props{};
        vkGetPhysicalDeviceMemoryProperties(device.m_phandle, &props);

        device.m_memstats.typecount = props.memoryTypeCount;
        device.m_memstats.maxallocations = device.m_properties.limits.maxMemoryAllocationCount;
        for (u32 i = 0; i < props.memoryTypeCount; ++i) {
            device.m_memstats.types[i].flags = props.memoryTypes[i].propertyFlags;
            device.m_memstats.types[i].heap = props.memoryTypes[i].heapIndex;
        }
        ConsoleLogger logger;
        LS_LOG_INFO(logger, std::format("maxMemAllocCount: {}, buffImageGranularity: {}, nonCoherentAtomSize: {}",
                    device.m_properties.limits.maxMemoryAllocationCount,
                    device.m_properties.limits.bufferImageGranularity,
                    device.m_properties.limits.nonCoherentAtomSize));

        for (u32 h = 0; h < props.memoryHeapCount; ++h) {
            const auto& heap = props.memoryHeaps[h];
            LS_LOG_INFO(logger, std::format("heap: {}: {} MB{}", h, heap.size >> 20,
                        (heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) ? " (device local)" : ""));
        }
        for (u32 i = 0; i < props.memoryTypeCount; ++i) {
            LS_LOG_INFO(logger, std::format("type: {}: heap: {}, {}", i, props.memoryTypes[i].heapIndex,
                        memoryFlagsString(props.memoryTypes[i].propertyFlags)));
        }

    }


    bool createDevice(Device& device, Window& window, const RendererConfig& config, Allocators::Arena& scratch)
    {
        Allocators::ArenaScope scope(scratch);
        if (!createInstance(device, config, scratch)) {
            return false;
        }
        if (config.validationlayers) {
            if(!createDebugMessenger(device)) {
                destroyDevice(device);
                return false;
            }
        }
        if (!createSurface(device, window)) {
            destroyDevice(device);
            return false;
        }

        if (!pickPhysicalDevice(device, scratch)) {
            destroyDevice(device);
            return false;
        }

        if (!createLogicalDevice(device)) {
            destroyDevice(device);
            return false;
        }

        initMemoryStats(device);
        return true;
    }

    void destroyDevice(Device& device)
    {
        if (device.m_memstats.totalcount != 0) {
            ConsoleLogger logger;
            LS_LOG_FATAL(logger, std::format("{} device memoryallocations still alive at shutdown", device.m_memstats.totalcount));
        }
        vkDestroyDevice(device.m_handle, nullptr);
        vkDestroySurfaceKHR(device.m_instance, device.m_surface, nullptr);
        destroyDebugUtilsMessenger(device.m_instance, device.m_debugmessenger, nullptr);
        vkDestroyInstance(device.m_instance, nullptr);
        device = {};
    }

    bool allocateMemory(Device& device, DeviceMemory& memory, const VkMemoryRequirements& requirements, VkMemoryPropertyFlags properties)
    {
        u32 memtype = 0;
        if (!findMemType(device, requirements.memoryTypeBits, properties, memtype)) {
            return VkCheck(VK_ERROR_FEATURE_NOT_PRESENT);
        }

        const VkMemoryAllocateInfo info {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = requirements.size,
            .memoryTypeIndex = memtype
        };

        if (!VkCheck(vkAllocateMemory(device.m_handle, &info, nullptr, &memory.m_memory))) {
            return false;
        }
        memory.m_size = requirements.size;
        memory.m_type = memtype;

        auto& type = device.m_memstats.types[memtype];
        ++type.count;
        type.bytes += memory.m_size;
        type.peakcount = std::max(type.peakcount, type.count);
        type.peakbytes = std::max(type.peakbytes, type.bytes);
        ++device.m_memstats.totalcount;
        device.m_memstats.totalbytes += memory.m_size;
        device.m_memstats.peaktotalcount = std::max(device.m_memstats.peaktotalcount, device.m_memstats.totalcount);
        return true;
    }

    void freeMemory(Device& device, DeviceMemory& memory)
    {
        if (memory.m_memory == VK_NULL_HANDLE) {
            return;
        }
        vkFreeMemory(device.m_handle, memory.m_memory, nullptr);
        auto& type = device.m_memstats.types[memory.m_type];
        --type.count;
        type.bytes -= memory.m_size;
        --device.m_memstats.totalcount;
        device.m_memstats.totalbytes -= memory.m_size;
    }

    VkFormat findDepthFormat(const Device& device)
    {
        for (VkFormat format : { VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT}) {
            VkFormatProperties properties;
            vkGetPhysicalDeviceFormatProperties(device.m_phandle, format, &properties);
            if (properties.optimalTilingFeatures & VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT) {
                return format;
            }
        }
        return VK_FORMAT_UNDEFINED;
    }

    // SwapChainSupportDetails Device::querySwapChainSupport(VkPhysicalDevice pdevice)
    // {
    //     SwapChainSupportDetails details;
    //
    //     VkCheck(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pdevice, m_surface, &details.capabilities));
    //
    //     uint32_t formaCount;
    //     VkCheck(vkGetPhysicalDeviceSurfaceFormatsKHR(pdevice, m_surface, &formaCount, nullptr));
    //
    //     if (formaCount != 0)
    //     {
    //         details.formats.resize(formaCount);
    //         VkCheck(vkGetPhysicalDeviceSurfaceFormatsKHR(pdevice, m_surface, &formaCount, details.formats.data()));
    //     }
    //
    //     uint32_t presentModeCount;
    //     VkCheck(vkGetPhysicalDeviceSurfacePresentModesKHR(pdevice, m_surface, &presentModeCount, nullptr));
    //
    //     if (presentModeCount != 0)
    //     {
    //         details.presentModes.resize(presentModeCount);
    //         VkCheck(vkGetPhysicalDeviceSurfacePresentModesKHR(pdevice, m_surface, &presentModeCount, details.presentModes.data()));
    //     }
    //
    //     return details;
    // }

    // VkFormat Device::findSupportedFormat(const std::vector<VkFormat>& formats,
    //                                      VkImageTiling tiling,
    //                                      VkFormatFeatureFlags flags)
    // {
    //     for (const auto format : formats) {
    //         VkFormatProperties properties;
    //         vkGetPhysicalDeviceFormatProperties(m_physicaldevice, format, &properties);
    //         if (tiling == VK_IMAGE_TILING_LINEAR && (properties.linearTilingFeatures & flags) == flags) {
    //             return format;
    //         } else if (tiling == VK_IMAGE_TILING_OPTIMAL && (properties.optimalTilingFeatures & flags) == flags) {
    //             return format;
    //         }
    //     }
    //     throw std::runtime_error("failed to find supported format");
    // }

    // VkFormat Device::depthformat()
    // {
    //     return findSupportedFormat(
    //             {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT},
    //              VK_IMAGE_TILING_OPTIMAL,
    //              VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
    // }
    //
    // bool Device::stenchilComponent(VkFormat format)
    // {
    //     return format == VK_FORMAT_D32_SFLOAT_S8_UINT || format == VK_FORMAT_D24_UNORM_S8_UINT;
    // }

} //namespace Lumos
