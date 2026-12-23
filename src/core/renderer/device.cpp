#include "device.h"
#include "types.h"
#include "../windowing/window.h"
#include "swapchain.h"
#include "buffer.h"
#include "errorcheck.h"
#include "engine/logging.h"

#include <stdexcept>
#include <cstring>
#include <format>
#include <set>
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


    Device::Device(Window& window, const RendererConfig config)
        : m_window(window)
        , m_config(config)
    {
        if (!createInstance()) {
            m_initialized = false;
            return;
        }
        if (config.validationlayers) {
            createDebugMessenger();
        }
        if (!createSurface()) {
            m_initialized = false;
            return;
        }
        pickPhysicalDevice();
        createLogicalDevice();
        m_initialized = true;
    }

    Device::~Device()
    {
        std::println("device destructor called");
        destroyDebugUtilsMessenger(m_instance, m_debugmessenger, nullptr);
        if (m_memstats.totalcount != 0) {
            ConsoleLogger logger;
            LS_LOG_FATAL(logger, std::format("{} device memoryallocations still alive at shgutdown", m_memstats.totalcount));
        }
        vkDestroyDevice(m_device, nullptr);
        vkDestroySurfaceKHR(m_instance, m_surface, nullptr);
        vkDestroyInstance(m_instance, nullptr);
    }
        
    VkDevice Device::device() const
    {
        return m_device;
    }

    VkPhysicalDevice Device::pdevice() const
    {
        return m_physicaldevice;
    }

    VkInstance Device::instance() const
    {
        return m_instance;
    }

    VkSurfaceKHR Device::surface() const
    {
        return m_surface;
    }

    VkQueue Device::graphicsQueue() const
    {
        return m_graphicsqueue;
    }

    VkQueue Device::presentQueue() const
    {
        return m_presentqueue;
    }

    VkPhysicalDeviceProperties Device::properties() const
    {
        return m_properties;
    }

    uint32_t Device::timestampvalidbits() const
    {
        return m_timestampvalidbits;
    }

    bool Device::initialized() const
    {
        return m_initialized;
    }

    QueueFamilyIndices Device::findQueueFamilies(VkPhysicalDevice pdevice)
    {
        QueueFamilyIndices indices;

        uint32_t familyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(pdevice, &familyCount, nullptr);

        std::vector<VkQueueFamilyProperties> queueFamilies(familyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(pdevice, &familyCount, queueFamilies.data());

        int i = 0;
        for (const auto& queFamily : queueFamilies)
        {
            if (queFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT)
            {
                indices.graphicsFamily = i;
            }

            VkBool32 presentSupport = false;
            vkGetPhysicalDeviceSurfaceSupportKHR(pdevice, i, m_surface, &presentSupport);

            if (presentSupport)
            {
                indices.presentFamily = i;
            }

            if (indices.isComplete())
            {
                break;
            }
            i++;
        }

        return indices;

    }

    SwapChainSupportDetails Device::querySwapChainSupport(VkPhysicalDevice pdevice)
    {
        SwapChainSupportDetails details;

        VkCheck(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(pdevice, m_surface, &details.capabilities));

        uint32_t formaCount;
        VkCheck(vkGetPhysicalDeviceSurfaceFormatsKHR(pdevice, m_surface, &formaCount, nullptr));

        if (formaCount != 0)
        {
            details.formats.resize(formaCount);
            VkCheck(vkGetPhysicalDeviceSurfaceFormatsKHR(pdevice, m_surface, &formaCount, details.formats.data()));
        }

        uint32_t presentModeCount;
        VkCheck(vkGetPhysicalDeviceSurfacePresentModesKHR(pdevice, m_surface, &presentModeCount, nullptr));

        if (presentModeCount != 0)
        {
            details.presentModes.resize(presentModeCount);
            VkCheck(vkGetPhysicalDeviceSurfacePresentModesKHR(pdevice, m_surface, &presentModeCount, details.presentModes.data()));
        }

        return details;
    }


    std::optional<uint32_t> Device::findMemoryType(uint32_t typefilter, VkMemoryPropertyFlags flags)
    {
        VkPhysicalDeviceMemoryProperties memproperties;
        vkGetPhysicalDeviceMemoryProperties(m_physicaldevice, &memproperties);

        for (size_t i = 0; i < memproperties.memoryTypeCount; i++)
        {
            if ((typefilter & (1 << i)) && (memproperties.memoryTypes[i].propertyFlags & flags) == flags)
            {
                return static_cast<uint32_t>(i);
            }
        }
        return std::nullopt;
    }

    /*********************/
    /****** PRIVATE ******/
    /*********************/

    bool Device::createInstance()
    {
        if (m_config.validationlayers && !checkValidationSupport()) {
            throw std::runtime_error("No validation layers are active");
        }

        VkApplicationInfo appinfo {
            .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
            .pApplicationName = m_config.name.c_str(),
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

        std::array<const char*, 8> extensions{};
        if (required.size() + 1 > extensions.size()) {
            return false;
        }
        std::ranges::copy(required, extensions.begin());
        u32 count = static_cast<u32>(required.size());
        if (m_config.validationlayers) {
            extensions[count++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;
        }
        instanceinfo.enabledExtensionCount = count;
        instanceinfo.ppEnabledExtensionNames = extensions.data();
        VkDebugUtilsMessengerCreateInfoEXT debuginfo{};
        if (m_config.validationlayers) {
            instanceinfo.enabledLayerCount = static_cast<uint32_t>(validationlayers.size());
            instanceinfo.ppEnabledLayerNames = validationlayers.data();
            populateDebugMessengerCreateInfo(debuginfo);
            instanceinfo.pNext = (VkDebugUtilsMessengerCreateInfoEXT*)&debuginfo;
        }
        else
        {
            instanceinfo.enabledLayerCount = 0;
            instanceinfo.pNext = nullptr;
        }

        return VkCheck(vkCreateInstance(&instanceinfo, nullptr, &m_instance));
    }

    bool Device::createSurface()
    {
        return VkCheck(glfwCreateWindowSurface(m_instance, m_window.m_window, nullptr, &m_surface));
    }

    void Device::pickPhysicalDevice()
    {
        uint32_t count = 0;
        VkCheck(vkEnumeratePhysicalDevices(m_instance, &count, nullptr));
        if (count == 0) {
            throw std::runtime_error("Failed to find physical device with vulkan support");
        }
        std::vector<VkPhysicalDevice> pdevices(count);
        VkCheck(vkEnumeratePhysicalDevices(m_instance, &count, pdevices.data()));
        for (const auto& device : pdevices) {
            if (deviceSuitable(device)) {
                m_physicaldevice = device;
                break;
            }
        }
        if (m_physicaldevice == VK_NULL_HANDLE) {
            throw std::runtime_error("failed to find suitable graphics device");
        }
    }

    void Device::createLogicalDevice()
    {
        vkGetPhysicalDeviceProperties(m_physicaldevice, &m_properties);
        QueueFamilyIndices indices = findQueueFamilies(m_physicaldevice);
        std::vector<VkDeviceQueueCreateInfo> queinfo{};
        std::set<uint32_t> uniquefamilies = { indices.graphicsFamily.value(), indices.presentFamily.value() };
        for (uint32_t family : uniquefamilies) {
            float quepriority = 1.0f;
            VkDeviceQueueCreateInfo deviceinfo {
                .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
                .queueFamilyIndex = family,
                .queueCount = 1,
                .pQueuePriorities = &quepriority
            };
            queinfo.push_back(deviceinfo);
        }

        uint32_t familycount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(m_physicaldevice, &familycount, nullptr);

        std::vector<VkQueueFamilyProperties> families(familycount);
        vkGetPhysicalDeviceQueueFamilyProperties(m_physicaldevice, &familycount, families.data());
        m_timestampvalidbits = families[indices.graphicsFamily.value()].timestampValidBits;
        initMemoryStats();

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
            .queueCreateInfoCount = static_cast<uint32_t>(uniquefamilies.size()),
            .pQueueCreateInfos = queinfo.data(),
            // device layers are deprecated and must be 0; validation is enabled on the instance
            .enabledLayerCount = 0,
            .enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size()),
            .ppEnabledExtensionNames = deviceExtensions.data(),
            // .pEnabledFeatures = &devicefeatures
        };

        VkCheck(vkCreateDevice(m_physicaldevice, &deviceinfo, nullptr, &m_device));
        vkGetDeviceQueue(m_device, indices.graphicsFamily.value(), 0, &m_graphicsqueue);
        vkGetDeviceQueue(m_device, indices.presentFamily.value(), 0, &m_presentqueue);
    }

    bool Device::deviceSuitable(VkPhysicalDevice pdevice)
    {
        VkPhysicalDeviceProperties deviceProperties;
        vkGetPhysicalDeviceProperties(pdevice, &deviceProperties);

        QueueFamilyIndices indices = findQueueFamilies(pdevice);

        bool extensionsSupported = checkDeviceExtensionSupport(pdevice);

        bool swapChainAdequate = false;
        if (extensionsSupported)
        {
            SwapChainSupportDetails swapChainSupport = querySwapChainSupport(pdevice);
            swapChainAdequate = !swapChainSupport.formats.empty() && !swapChainSupport.presentModes.empty();
        }

        VkPhysicalDeviceFeatures supportedFeatures;
        vkGetPhysicalDeviceFeatures(pdevice, &supportedFeatures);

        return indices.isComplete() && extensionsSupported && swapChainAdequate && supportedFeatures.samplerAnisotropy;
    }

    bool Device::checkDeviceExtensionSupport(VkPhysicalDevice pdevice)
    {
        uint32_t deviceExtensionCount;
        vkEnumerateDeviceExtensionProperties(pdevice, nullptr, &deviceExtensionCount, nullptr);

        std::vector<VkExtensionProperties> availableExtensions(deviceExtensionCount);
        vkEnumerateDeviceExtensionProperties(pdevice, nullptr, &deviceExtensionCount, availableExtensions.data());

        std::set<std::string> requiredExtensions(deviceExtensions.begin(), deviceExtensions.end());
        for (const auto& extension : availableExtensions)
        {
            requiredExtensions.erase(extension.extensionName);
        }
        return requiredExtensions.empty();
    }

    bool Device::checkValidationSupport() const
    {
        uint32_t count;
        VkCheck(vkEnumerateInstanceLayerProperties(&count, nullptr));
        std::vector<VkLayerProperties> layers(count);
        VkCheck(vkEnumerateInstanceLayerProperties(&count, layers.data()));
        for (const char* vallayer : validationlayers) {
            bool found = false;
            for (const auto& layer : layers) {
                std::println("layer name: {}", layer.layerName);
                if (strcmp(vallayer, layer.layerName) == 0) {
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

    void Device::createDebugMessenger()
    {
        VkDebugUtilsMessengerCreateInfoEXT debuginfo{};
        populateDebugMessengerCreateInfo(debuginfo);
        VkCheck(debugUtilsMessenger(m_instance, &debuginfo, nullptr, &m_debugmessenger));
    }

    VkFormat Device::findSupportedFormat(const std::vector<VkFormat>& formats,
                                         VkImageTiling tiling,
                                         VkFormatFeatureFlags flags)
    {
        for (const auto format : formats) {
            VkFormatProperties properties;
            vkGetPhysicalDeviceFormatProperties(m_physicaldevice, format, &properties);
            if (tiling == VK_IMAGE_TILING_LINEAR && (properties.linearTilingFeatures & flags) == flags) {
                return format;
            } else if (tiling == VK_IMAGE_TILING_OPTIMAL && (properties.optimalTilingFeatures & flags) == flags) {
                return format;
            }
        }
        throw std::runtime_error("failed to find supported format");
    }

    VkFormat Device::depthformat()
    {
        return findSupportedFormat(
                {VK_FORMAT_D32_SFLOAT, VK_FORMAT_D32_SFLOAT_S8_UINT, VK_FORMAT_D24_UNORM_S8_UINT},
                 VK_IMAGE_TILING_OPTIMAL,
                 VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT);
    }

    bool Device::stenchilComponent(VkFormat format)
    {
        return format == VK_FORMAT_D32_SFLOAT_S8_UINT || format == VK_FORMAT_D24_UNORM_S8_UINT;
    }

    const DeviceMemoryStats& Device::memoryStats() const
    {
        return m_memstats;
    }

    bool Device::allocateMemory(DeviceMemory& memory, const VkMemoryRequirements requirements, VkMemoryPropertyFlags properties)
    {
        const std::optional<u32> memtype = findMemoryType(requirements.memoryTypeBits, properties);
        if (!memtype) {
            return VkCheck(VK_ERROR_FEATURE_NOT_PRESENT);
        }

        const VkMemoryAllocateInfo info {
            .sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,
            .allocationSize = requirements.size,
            .memoryTypeIndex = *memtype
        };
        if (!VkCheck(vkAllocateMemory(m_device, &info, nullptr, &memory.m_memory))) {
            return false;
        }
        memory.m_size = requirements.size;
        memory.m_type = *memtype;

        auto& type = m_memstats.types[*memtype];
        ++type.count;
        type.bytes += memory.m_size;
        type.peakcount = std::max(type.peakcount, type.count);
        type.peakbytes = std::max(type.peakbytes, type.bytes);
        ++m_memstats.totalcount;
        m_memstats.totalbytes += memory.m_size;
        m_memstats.peaktotalcount = std::max(m_memstats.peaktotalcount, m_memstats.totalcount);
        return true;
    }

    void Device::freeMemory(DeviceMemory& memory)
    {
        if (memory.m_memory == VK_NULL_HANDLE) {
            return;
        }
        vkFreeMemory(m_device, memory.m_memory, nullptr);
        auto& type = m_memstats.types[memory.m_type];
        --type.count;
        type.bytes -= memory.m_size;
        --m_memstats.totalcount;
        m_memstats.totalbytes -= memory.m_size;
    }

    void Device::initMemoryStats()
    {
        VkPhysicalDeviceMemoryProperties props{};
        vkGetPhysicalDeviceMemoryProperties(m_physicaldevice, &props);

        m_memstats.typecount = props.memoryTypeCount;
        m_memstats.maxallocations = m_properties.limits.maxMemoryAllocationCount;
        for (uint32_t i = 0; i < props.memoryTypeCount; ++i) {
            m_memstats.types[i].flags = props.memoryTypes[i].propertyFlags;
            m_memstats.types[i].heap = props.memoryTypes[i].heapIndex;
        }
        ConsoleLogger logger;
        LS_LOG_INFO(logger, std::format("maxMemAllocCount: {}, buffImageGranularity: {}, nonCoherentAtomSize: {}",
                    m_properties.limits.maxMemoryAllocationCount,
                    m_properties.limits.bufferImageGranularity,
                    m_properties.limits.nonCoherentAtomSize));
        for (uint32_t h = 0; h < props.memoryHeapCount; ++h) {
            const auto& heap = props.memoryHeaps[h];
            LS_LOG_INFO(logger, std::format("heap: {}: {} MB{}", h, heap.size >> 20,
                        (heap.flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) ? " (device local)" : ""));
        }
        for (uint32_t i = 0; i < props.memoryTypeCount; ++i) {
            LS_LOG_INFO(logger, std::format("type: {}: heap: {}, {}", i, props.memoryTypes[i].heapIndex,
                        memoryFlagsString(props.memoryTypes[i].propertyFlags)));
        }
    }


} //namespace Lumos
