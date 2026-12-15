#include "Device.h"

#include "AccelerationStructure.h"
#include "Buffer.h"
#include "ComputePipeline.h"
#include "Descriptor.h"
#include "DynamicBuffer.h"
#include "Error.h"
#include "Extension.h"
#include "Image.h"
#include "Log.h"
#include "Pass.h"
#include "Pipeline.h"
#include "RayTracingPipeline.h"
#include "RenderGraph.h"
#include "Scene.h"
#include "Shader.h"
#include "Texture.h"

#include <cstring>

#if MANDRILL_LINUX || MANDRILL_MACOS
#include <csignal>
#endif

using namespace Mandrill;

#if defined(_DEBUG)
static VKAPI_ATTR VkBool32 VKAPI_CALL debugCallback(VkDebugUtilsMessageSeverityFlagBitsEXT messageSeverity,
                                                    VkDebugUtilsMessageTypeFlagsEXT messageType,
                                                    const VkDebugUtilsMessengerCallbackDataEXT* pCallbackData,
                                                    void* pUserData)
{
    // clang-format off
    switch (messageSeverity) {
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT:
        Log::Warning("{}: {}", pCallbackData->pMessageIdName, pCallbackData->pMessage);
        break;
    case VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT:
        Log::Error("{}: {}", pCallbackData->pMessageIdName, pCallbackData->pMessage);
#if MANDRILL_WINDOWS 
        __debugbreak();                     // Vulkan encountered an error and since you are running Mandrill
#elif MANDRILL_LINUX || MANDRILL_MACOS      // in debug mode, the execution is halted. You can inspect the log,
        std::raise(SIGTRAP);                // and the call stack in your debugger to find out where in the code
#endif                                      // the error was encountered.
        break; 
    }
    // clang-format on

    return VK_FALSE;
}

static VkResult createDebugUtilsMessengerEXT(VkInstance instance, const VkDebugUtilsMessengerCreateInfoEXT* pCreateInfo,
                                             const VkAllocationCallbacks* pAllocator,
                                             VkDebugUtilsMessengerEXT* pDebugMessenger)
{
    auto func = (PFN_vkCreateDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkCreateDebugUtilsMessengerEXT");
    if (func != nullptr) {
        return func(instance, pCreateInfo, pAllocator, pDebugMessenger);
    } else {
        return VK_ERROR_EXTENSION_NOT_PRESENT;
    }
}

static void destroyDebugUtilsMessengerEXT(VkInstance instance, VkDebugUtilsMessengerEXT debugMessenger,
                                          const VkAllocationCallbacks* pAllocator)
{
    auto func = (PFN_vkDestroyDebugUtilsMessengerEXT)vkGetInstanceProcAddr(instance, "vkDestroyDebugUtilsMessengerEXT");
    if (func != nullptr) {
        func(instance, debugMessenger, pAllocator);
    }
}

static void populateDebugMessengerCreateInfo(VkDebugUtilsMessengerCreateInfoEXT& ci)
{
    ci = {
        .sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT,
        .messageSeverity =
            VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT,
        .messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                       VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT,
        .pfnUserCallback = debugCallback,
    };
}

void Device::createDebugMessenger()
{
    VkDebugUtilsMessengerCreateInfoEXT ci;
    populateDebugMessengerCreateInfo(ci);

    Check::Vk(createDebugUtilsMessengerEXT(mInstance, &ci, nullptr, &mDebugMessenger));
}

#endif

Device::Device(GLFWwindow* pWindow, const std::vector<const char*>& extensions, VkPhysicalDeviceFeatures2* pFeatures,
               uint32_t physicalDeviceIndex, uint32_t framesInFlightCount)
    : mpWindow(pWindow), mVsync(true), mRayTracingSupport(false), mFramesInFlightCount(framesInFlightCount)
{
    if (mFramesInFlightCount == 0) {
        Log::Error("Device: At least one frame in flight is needed");
        mFramesInFlightCount = 1;
    }

    createInstance();

#if defined(_DEBUG)
    createDebugMessenger();
#endif

    createSurface();
    createDevice(extensions, pFeatures, physicalDeviceIndex);
    createCommandPool();
    createExtensionProcAddrs();
}

Device::~Device()
{
    if (mCommandPool) {
        vkDestroyCommandPool(mDevice, mCommandPool, nullptr);
    }
    if (mDevice) {
        vkDestroyDevice(mDevice, nullptr);
    }
    if (mSurface) {
        vkDestroySurfaceKHR(mInstance, mSurface, nullptr);
    }

#if defined(_DEBUG)
    destroyDebugUtilsMessengerEXT(mInstance, mDebugMessenger, nullptr);
#endif

    if (mInstance) {
        vkDestroyInstance(mInstance, nullptr);
    }
}

VkSampleCountFlagBits Device::getSampleCount() const
{
    VkSampleCountFlags counts = mProperties.physicalDevice.limits.framebufferColorSampleCounts &
                                mProperties.physicalDevice.limits.framebufferDepthSampleCounts;

    if (counts & VK_SAMPLE_COUNT_64_BIT) {
        return VK_SAMPLE_COUNT_64_BIT;
    }
    if (counts & VK_SAMPLE_COUNT_32_BIT) {
        return VK_SAMPLE_COUNT_32_BIT;
    }
    if (counts & VK_SAMPLE_COUNT_16_BIT) {
        return VK_SAMPLE_COUNT_16_BIT;
    }
    if (counts & VK_SAMPLE_COUNT_8_BIT) {
        return VK_SAMPLE_COUNT_8_BIT;
    }
    if (counts & VK_SAMPLE_COUNT_4_BIT) {
        return VK_SAMPLE_COUNT_4_BIT;
    }
    if (counts & VK_SAMPLE_COUNT_2_BIT) {
        return VK_SAMPLE_COUNT_2_BIT;
    }

    return VK_SAMPLE_COUNT_1_BIT;
}


void Device::createInstance()
{
    VkApplicationInfo ai = {
        .sType = VK_STRUCTURE_TYPE_APPLICATION_INFO,
        .pApplicationName = "Mandrill App",
        .applicationVersion = VK_MAKE_API_VERSION(0, 1, 0, 0),
        .pEngineName = MANDRILL_NAME,
        .engineVersion = VK_MAKE_API_VERSION(0, MANDRILL_VERSION_MAJOR, MANDRILL_VERSION_MINOR, MANDRILL_VERSION_PATCH),
        .apiVersion = VK_API_VERSION_1_4,
    };

    uint32_t n;
    std::vector<const char*> extensions;

    // A headless device needs no surface extensions from GLFW
    if (!isHeadless()) {
        const char** tmp = glfwGetRequiredInstanceExtensions(&n);

        if (!tmp) {
            Log::Error("No Vulkan instance extensions found for GLFW.");
            Check::GLFW();
        }

        extensions.assign(tmp, tmp + n);

        Log::Debug("GLFW required instance extensions ({}):", n);
        for (auto& e : extensions) {
            Log::Debug(" * {}", e);
        }
    }

    VkInstanceCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO,
        .pApplicationInfo = &ai,
    };

#if defined(_DEBUG)
    // Use validation layers
    std::vector<const char*> layers = {"VK_LAYER_KHRONOS_validation"};

    Check::Vk(vkEnumerateInstanceLayerProperties(&n, nullptr));
    std::vector<VkLayerProperties> props(n);
    Check::Vk(vkEnumerateInstanceLayerProperties(&n, props.data()));

    Log::Debug("Available layers ({}):", count(props));
    for (auto& p : props) {
        Log::Debug(" * {}", p.layerName);
    }

    if (std::find_if(props.begin(), props.end(), [layers](const VkLayerProperties& p) {
            return std::string(p.layerName) == std::string(layers[0]);
        }) == props.end()) {
        Log::Error("Validation layer not supported");
    }

    ci.enabledLayerCount = count(layers);
    ci.ppEnabledLayerNames = layers.data();

    extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
#endif

    ci.enabledExtensionCount = count(extensions);
    ci.ppEnabledExtensionNames = extensions.data();

    Check::Vk(vkCreateInstance(&ci, nullptr, &mInstance));

    uint32_t version;
    Check::Vk(vkEnumerateInstanceVersion(&version));
    Log::Info("Created Vulkan instance: {}.{}.{}", VK_API_VERSION_MAJOR(version), VK_API_VERSION_MINOR(version),
              VK_API_VERSION_PATCH(version));
}

// Check if device supports requested extensions
static bool checkDeviceExtensionSupport(VkPhysicalDevice physicalDevice, std::vector<const char*> requestedExtensions,
                                        bool print = false)
{
    uint32_t n;
    Check::Vk(vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &n, nullptr));
    std::vector<VkExtensionProperties> availableExtensions(n);
    Check::Vk(vkEnumerateDeviceExtensionProperties(physicalDevice, nullptr, &n, availableExtensions.data()));

    if (print) {
        Log::Info("Requesting device extensions ({}):", count(requestedExtensions));
        for (auto& e : requestedExtensions) {
            Log::Info(" * {}", e);
        }

        Log::Debug("Available device extensions ({}):", n);
        for (auto& e : availableExtensions) {
            Log::Debug(" * {}", e.extensionName);
        }
    }

    bool result = true;
    for (auto& e : requestedExtensions) {
        bool found = false;

        if (std::find_if(availableExtensions.begin(), availableExtensions.end(), [e](const VkExtensionProperties& p) {
                return std::string(p.extensionName) == std::string(e);
            }) != availableExtensions.end()) {
            found = true;
        }

        if (!found) {
            if (print) {
                Log::Error("The requested extension {} is not available", e);
            }
            result = false;
        }
    }

    return result;
}

static uint32_t getQueueFamilyIndex(VkPhysicalDevice physicalDevice, VkSurfaceKHR surface,
                                    VkQueueFlags requiredFamilyFlags)
{
    uint32_t count;
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &count, nullptr);
    std::vector<VkQueueFamilyProperties> queueFamilyProperties(count);
    vkGetPhysicalDeviceQueueFamilyProperties(physicalDevice, &count, queueFamilyProperties.data());

    if (!count) {
        Log::Error("No Vulkan queue family available");
        return std::numeric_limits<uint32_t>::max();
    }

    Log::Debug("Available queue families for selected device: {}", count);

    uint32_t index = 0;
    for (auto& p : queueFamilyProperties) {
        if (p.queueFlags & requiredFamilyFlags) {
            break;
        }
        index++;
    }

    if (index == count) {
        Log::Error("No Vulkan queue found for requested families");
        return std::numeric_limits<uint32_t>::max();
    }

    // Check that the selected queue family supports PRESENT, unless the device is headless and has no surface
    if (surface) {
        VkBool32 supported;
        Check::Vk(vkGetPhysicalDeviceSurfaceSupportKHR(physicalDevice, index, surface, &supported));
        if (!supported) {
            Log::Error("Selected queue family does not support PRESENT");
            return std::numeric_limits<uint32_t>::max();
        }
    }

    return index;
}

// OR the feature flags of src into dst, which must be of the same type. Only the feature structs used by Mandrill's
// default chain are known, returns false if the type is unknown.
static bool mergeFeatures(VkBaseOutStructure* pDst, const VkBaseOutStructure* pSrc)
{
    size_t size;
    switch (pDst->sType) {
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2:
        size = sizeof(VkPhysicalDeviceFeatures2);
        break;
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES:
        size = sizeof(VkPhysicalDeviceVulkan11Features);
        break;
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES:
        size = sizeof(VkPhysicalDeviceVulkan12Features);
        break;
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES:
        size = sizeof(VkPhysicalDeviceVulkan13Features);
        break;
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES:
        size = sizeof(VkPhysicalDeviceVulkan14Features);
        break;
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR:
        size = sizeof(VkPhysicalDeviceAccelerationStructureFeaturesKHR);
        break;
    case VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR:
        size = sizeof(VkPhysicalDeviceRayTracingPipelineFeaturesKHR);
        break;
    default:
        return false;
    }

    // All of these structs are sType and pNext followed by only VkBool32 members
    constexpr size_t offset = sizeof(VkBaseOutStructure);
    const size_t n = (size - offset) / sizeof(VkBool32);
    auto* dst = reinterpret_cast<VkBool32*>(reinterpret_cast<uint8_t*>(pDst) + offset);
    auto* src = reinterpret_cast<const VkBool32*>(reinterpret_cast<const uint8_t*>(pSrc) + offset);
    for (size_t i = 0; i < n; i++) {
        dst[i] = dst[i] || src[i] ? VK_TRUE : VK_FALSE;
    }

    return true;
}

// Append extensions to a list, skipping those already listed
static void appendUnique(std::vector<const char*>& list, const std::vector<const char*>& extensions)
{
    for (const char* e : extensions) {
        if (std::find_if(list.begin(), list.end(), [e](const char* l) { return std::strcmp(l, e) == 0; }) ==
            list.end()) {
            list.push_back(e);
        }
    }
}

void Device::createDevice(const std::vector<const char*>& extensions, VkPhysicalDeviceFeatures2* pFeatures,
                          uint32_t physicalDeviceIndex)
{
    std::vector<const char*> raytracingExtensions = {
        VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
        VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME,
        VK_KHR_RAY_TRACING_PIPELINE_EXTENSION_NAME,
    };

    std::vector<const char*> deviceExtensions;
    // A headless device has no swapchain to present through
    if (!isHeadless()) {
        deviceExtensions.push_back(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
    }
    appendUnique(deviceExtensions, extensions);

    // Iterate all physical devices
    uint32_t n = 0;
    Check::Vk(vkEnumeratePhysicalDevices(mInstance, &n, nullptr));
    if (n == 0) {
        Log::Error("No Vulkan physical devices available");
        return;
    }

    std::vector<VkPhysicalDevice> physicalDevices(n);
    Check::Vk(vkEnumeratePhysicalDevices(mInstance, &n, physicalDevices.data()));

    if (physicalDeviceIndex != std::numeric_limits<uint32_t>::max()) {
        if (physicalDeviceIndex >= n) {
            Log::Error("Requested device index out-of-bounds: {} ({} available)", physicalDeviceIndex, n);
            return;
        }
    } else {
        physicalDeviceIndex = 0;
        for (uint32_t i = 0; i < n; i++) {
            VkPhysicalDeviceProperties2 prop = {
                .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
            };

            vkGetPhysicalDeviceProperties2(physicalDevices[i], &prop);

            if (prop.properties.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                physicalDeviceIndex = i;
                break;
            }
        }
    }


    Log::Info("Available devices ({}):", n);
    for (uint32_t i = 0; i < n; i++) {
        VkPhysicalDeviceRayTracingPipelinePropertiesKHR rtp = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_PROPERTIES_KHR,
        };

        VkPhysicalDeviceAccelerationStructurePropertiesKHR asp = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR,
            .pNext = &rtp,
        };

        VkPhysicalDeviceDescriptorBufferPropertiesEXT descriptorBuffer = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DESCRIPTOR_BUFFER_PROPERTIES_EXT,
            .pNext = &asp,
        };

        VkPhysicalDeviceDriverProperties driver = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES,
            .pNext = &descriptorBuffer,
        };

        VkPhysicalDeviceProperties2 prop = {
            .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2,
            .pNext = &driver,
        };

        vkGetPhysicalDeviceProperties2(physicalDevices[i], &prop);

        if (i == physicalDeviceIndex) {
            mPhysicalDevice = physicalDevices[i];
            vkGetPhysicalDeviceProperties(mPhysicalDevice, &mProperties.physicalDevice);
            vkGetPhysicalDeviceMemoryProperties(mPhysicalDevice, &mProperties.memory);
            mProperties.rayTracingPipeline = rtp;
            mProperties.accelerationStructure = asp;
        }

        Log::Info(" * [{}] {}, driver: {} {}, Vulkan {}.{}.{} {}", i, prop.properties.deviceName, driver.driverName,
                  driver.driverInfo, VK_API_VERSION_MAJOR(prop.properties.apiVersion),
                  VK_API_VERSION_MINOR(prop.properties.apiVersion), VK_API_VERSION_PATCH(prop.properties.apiVersion),
                  i == physicalDeviceIndex ? "(chosen)" : "");
    }

    // Check for ray tracing support
    bool print = false;
    mRayTracingSupport = checkDeviceExtensionSupport(mPhysicalDevice, raytracingExtensions, print);

    if (mRayTracingSupport) {
        appendUnique(deviceExtensions, raytracingExtensions);
    } else {
        Log::Warning("The chosen physical device does not support ray tracing");
    }

    // Check for extension support
    print = true;
    if (!checkDeviceExtensionSupport(mPhysicalDevice, deviceExtensions, print)) {
        Log::Error("The chosen physical device does not support the requested extensions");
        return;
    }

    mQueueFamilyIndex = getQueueFamilyIndex(mPhysicalDevice, mSurface,
                                            VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT | VK_QUEUE_TRANSFER_BIT);

    float queuePriority = 1.0f;
    VkDeviceQueueCreateInfo queueCreateInfo = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO,
        .queueFamilyIndex = mQueueFamilyIndex,
        .queueCount = 1,
        .pQueuePriorities = &queuePriority,
    };

    VkPhysicalDeviceVulkan14Features supported14 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES,
    };
    VkPhysicalDeviceVulkan13Features supported13 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .pNext = &supported14,
    };
    VkPhysicalDeviceVulkan12Features supported12 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
        .pNext = &supported13,
    };
    VkPhysicalDeviceVulkan11Features supported11 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
        .pNext = &supported12,
    };
    VkPhysicalDeviceFeatures2 supported2 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        .pNext = &supported11,
    };
    vkGetPhysicalDeviceFeatures2(mPhysicalDevice, &supported2);

    // Required features are needed by Mandrill, optional ones are only enabled if supported
    std::vector<const char*> missingRequired;
    std::vector<const char*> missingOptional;

    auto required = [&](VkBool32 supported, const char* name) -> VkBool32 {
        if (!supported) {
            missingRequired.push_back(name);
        }
        return VK_TRUE;
    };

    auto optional = [&](VkBool32 supported, const char* name) -> VkBool32 {
        if (!supported) {
            missingOptional.push_back(name);
        }
        return supported;
    };

    // Default features
    VkPhysicalDeviceFeatures2 features2 = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2,
        .features =
            {
                .independentBlend = optional(supported2.features.independentBlend, "independentBlend"),
                .geometryShader = optional(supported2.features.geometryShader, "geometryShader"),
                .tessellationShader = optional(supported2.features.tessellationShader, "tessellationShader"),
                .fillModeNonSolid = optional(supported2.features.fillModeNonSolid, "fillModeNonSolid"),
                .wideLines = optional(supported2.features.wideLines, "wideLines"),
                .largePoints = optional(supported2.features.largePoints, "largePoints"),
                .samplerAnisotropy = optional(supported2.features.samplerAnisotropy, "samplerAnisotropy"),
                .vertexPipelineStoresAndAtomics =
                    optional(supported2.features.vertexPipelineStoresAndAtomics, "vertexPipelineStoresAndAtomics"),
                .fragmentStoresAndAtomics =
                    optional(supported2.features.fragmentStoresAndAtomics, "fragmentStoresAndAtomics"),
                .shaderInt64 = optional(supported2.features.shaderInt64, "shaderInt64"),
            },
    };

    // Ray-tracing features
    VkPhysicalDeviceRayTracingPipelineFeaturesKHR rtFeatures = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_TRACING_PIPELINE_FEATURES_KHR,
        .rayTracingPipeline = VK_TRUE,
    };

    VkPhysicalDeviceAccelerationStructureFeaturesKHR asFeature = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR,
        .pNext = &rtFeatures,
        .accelerationStructure = VK_TRUE,
    };

    VkPhysicalDeviceVulkan11Features vk11Features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES,
        // Hook on the ray tracing features
        .pNext = mRayTracingSupport ? &asFeature : nullptr,
    };

    VkPhysicalDeviceVulkan12Features vk12Features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES,
        .pNext = &vk11Features,
        .uniformAndStorageBuffer8BitAccess =
            optional(supported12.uniformAndStorageBuffer8BitAccess, "uniformAndStorageBuffer8BitAccess"),
        .descriptorIndexing = mRayTracingSupport ? supported12.descriptorIndexing : VK_FALSE,
        .timelineSemaphore = optional(supported12.timelineSemaphore, "timelineSemaphore"),
        .bufferDeviceAddress = required(supported12.bufferDeviceAddress, "bufferDeviceAddress"),
        .vulkanMemoryModel = optional(supported12.vulkanMemoryModel, "vulkanMemoryModel"),
        .vulkanMemoryModelDeviceScope =
            optional(supported12.vulkanMemoryModelDeviceScope, "vulkanMemoryModelDeviceScope"),
    };

    VkPhysicalDeviceVulkan13Features vk13Features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES,
        .pNext = &vk12Features,
        .shaderDemoteToHelperInvocation =
            optional(supported13.shaderDemoteToHelperInvocation, "shaderDemoteToHelperInvocation"),
        .synchronization2 = required(supported13.synchronization2, "synchronization2"),
        .dynamicRendering = required(supported13.dynamicRendering, "dynamicRendering"),
    };

    VkPhysicalDeviceVulkan14Features vk14Features = {
        .sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_4_FEATURES,
        .pNext = &vk13Features,
        .dynamicRenderingLocalRead = optional(supported14.dynamicRenderingLocalRead, "dynamicRenderingLocalRead"),
        .pushDescriptor = required(supported14.pushDescriptor, "pushDescriptor"),
    };

    features2.pNext = &vk14Features;

    auto join = [](const std::vector<const char*>& names) {
        std::string joined;
        for (const char* name : names) {
            joined += joined.empty() ? name : std::string(", ") + name;
        }
        return joined;
    };

    if (!missingRequired.empty()) {
        Log::Error("The chosen physical device does not support the required features: {}", join(missingRequired));
        return;
    }

    if (!missingOptional.empty()) {
        Log::Warning("The chosen physical device does not support these optional features, which are left "
                     "disabled: {}",
                     join(missingOptional));
    }

    // Merge the features requested by the caller into the default features
    std::vector<std::pair<VkBaseOutStructure*, VkBaseOutStructure*>> relinked;
    {
        VkBaseOutStructure* pTail = reinterpret_cast<VkBaseOutStructure*>(&features2);
        while (pTail->pNext) {
            pTail = pTail->pNext;
        }

        std::vector<VkBaseOutStructure*> requested;
        for (auto* p = reinterpret_cast<VkBaseOutStructure*>(pFeatures); p; p = p->pNext) {
            requested.push_back(p);
        }

        for (VkBaseOutStructure* pSrc : requested) {
            // Find a struct of the same type in Mandrill's chain
            VkBaseOutStructure* pDst = reinterpret_cast<VkBaseOutStructure*>(&features2);
            while (pDst && pDst->sType != pSrc->sType) {
                pDst = pDst->pNext;
            }

            if (pDst) {
                if (!mergeFeatures(pDst, pSrc)) {
                    // A struct the caller appended earlier, which cannot be merged since its layout is unknown
                    Log::Warning("Requested feature struct of type {} is listed more than once, ignoring duplicate",
                                 static_cast<int>(pSrc->sType));
                }
                continue;
            }

            relinked.emplace_back(pSrc, pSrc->pNext);
            pSrc->pNext = nullptr;
            pTail->pNext = pSrc;
            pTail = pSrc;
        }
    }

    VkDeviceCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO,
        .pNext = &features2,
        .queueCreateInfoCount = 1,
        .pQueueCreateInfos = &queueCreateInfo,
        .enabledExtensionCount = count(deviceExtensions),
        .ppEnabledExtensionNames = deviceExtensions.data(),
    };

    VkResult result = vkCreateDevice(mPhysicalDevice, &ci, nullptr, &mDevice);

    // Restore the caller's chain
    for (auto& [pStruct, pNext] : relinked) {
        pStruct->pNext = pNext;
    }

    Check::Vk(result);
}

void Device::createCommandPool()
{
    VkCommandPoolCreateInfo ci = {
        .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
        .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
        .queueFamilyIndex = mQueueFamilyIndex,
    };

    Check::Vk(vkCreateCommandPool(mDevice, &ci, nullptr, &mCommandPool));
    vkGetDeviceQueue(mDevice, mQueueFamilyIndex, 0, &mQueue);
}

void Device::createSurface()
{
    // A headless device has no window to present to
    if (isHeadless()) {
        return;
    }

    Check::Vk(glfwCreateWindowSurface(mInstance, mpWindow, nullptr, &mSurface));
}

void Device::createExtensionProcAddrs()
{
    vkCmdPushDescriptorSetKHR =
        reinterpret_cast<PFN_vkCmdPushDescriptorSetKHR>(vkGetDeviceProcAddr(mDevice, "vkCmdPushDescriptorSetKHR"));
    vkCreateRayTracingPipelinesKHR = reinterpret_cast<PFN_vkCreateRayTracingPipelinesKHR>(
        vkGetDeviceProcAddr(mDevice, "vkCreateRayTracingPipelinesKHR"));
    vkCmdBuildAccelerationStructuresKHR = reinterpret_cast<PFN_vkCmdBuildAccelerationStructuresKHR>(
        vkGetDeviceProcAddr(mDevice, "vkCmdBuildAccelerationStructuresKHR"));
    vkCreateAccelerationStructureKHR = reinterpret_cast<PFN_vkCreateAccelerationStructureKHR>(
        vkGetDeviceProcAddr(mDevice, "vkCreateAccelerationStructureKHR"));
    vkDestroyAccelerationStructureKHR = reinterpret_cast<PFN_vkDestroyAccelerationStructureKHR>(
        vkGetDeviceProcAddr(mDevice, "vkDestroyAccelerationStructureKHR"));
    vkGetAccelerationStructureBuildSizesKHR = reinterpret_cast<PFN_vkGetAccelerationStructureBuildSizesKHR>(
        vkGetDeviceProcAddr(mDevice, "vkGetAccelerationStructureBuildSizesKHR"));
    vkGetAccelerationStructureDeviceAddressKHR = reinterpret_cast<PFN_vkGetAccelerationStructureDeviceAddressKHR>(
        vkGetDeviceProcAddr(mDevice, "vkGetAccelerationStructureDeviceAddressKHR"));
    vkGetRayTracingShaderGroupHandlesKHR = reinterpret_cast<PFN_vkGetRayTracingShaderGroupHandlesKHR>(
        vkGetDeviceProcAddr(mDevice, "vkGetRayTracingShaderGroupHandlesKHR"));
    vkCmdTraceRaysKHR = reinterpret_cast<PFN_vkCmdTraceRaysKHR>(vkGetDeviceProcAddr(mDevice, "vkCmdTraceRaysKHR"));
    vkSetDebugUtilsObjectNameEXT = reinterpret_cast<PFN_vkSetDebugUtilsObjectNameEXT>(
        vkGetDeviceProcAddr(mDevice, "vkSetDebugUtilsObjectNameEXT"));
}

ptr<AccelerationStructure> Device::createAccelerationStructure(std::weak_ptr<Scene> wpScene,
                                                               VkBuildAccelerationStructureFlagsKHR flags)
{
    return make_ptr<AccelerationStructure>(shared_from_this(), wpScene, flags);
}

ptr<Buffer> Device::createBuffer(VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags properties)
{
    return make_ptr<Buffer>(shared_from_this(), size, usage, properties);
}

ptr<Camera> Device::createCamera()
{
    return make_ptr<Camera>(shared_from_this());
}

ptr<Descriptor> Device::createDescriptor(const std::vector<DescriptorDesc>& desc, VkDescriptorSetLayout layout)
{
    return make_ptr<Descriptor>(shared_from_this(), desc, layout);
}

ptr<DynamicBuffer> Device::createDynamicBuffer(VkDeviceSize elementSize, uint32_t elementCount,
                                               VkBufferUsageFlags usage)
{
    return make_ptr<DynamicBuffer>(shared_from_this(), elementSize, elementCount, usage);
}

ptr<DynamicBuffer> Device::createPerFrameBuffer(VkDeviceSize elementSize, VkBufferUsageFlags usage)
{
    return make_ptr<DynamicBuffer>(shared_from_this(), elementSize, mFramesInFlightCount, usage);
}

ptr<Image> Device::createImage(uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevels,
                               VkSampleCountFlagBits samples, VkFormat format, VkImageTiling tiling,
                               VkImageUsageFlags usage, VkMemoryPropertyFlags properties)
{
    return make_ptr<Image>(shared_from_this(), width, height, depth, mipLevels, samples, format, tiling, usage,
                           properties);
}

ptr<Image> Device::createImage(uint32_t width, uint32_t height, uint32_t depth, uint32_t mipLevels,
                               VkSampleCountFlagBits samples, VkFormat format, VkImageTiling tiling,
                               VkImageUsageFlags usage, VkDeviceMemory memory, VkDeviceSize offset)
{
    return make_ptr<Image>(shared_from_this(), width, height, depth, mipLevels, samples, format, tiling, usage, memory,
                           offset);
}

ptr<Pass> Device::createPass(std::vector<ptr<Image>> colorAttachments, ptr<Image> pDepthAttachment)
{
    return make_ptr<Pass>(shared_from_this(), colorAttachments, pDepthAttachment);
}

ptr<Pass> Device::createPass(VkExtent2D extent, VkFormat format, uint32_t colorAttachmentCount, bool depthAttachment,
                             VkSampleCountFlagBits sampleCount)
{
    return make_ptr<Pass>(shared_from_this(), extent, format, colorAttachmentCount, depthAttachment, sampleCount);
}

ptr<Pass> Device::createPass(VkExtent2D extent, std::vector<VkFormat> formats, bool depthAttachment,
                             VkSampleCountFlagBits sampleCount)
{
    return make_ptr<Pass>(shared_from_this(), extent, formats, depthAttachment, sampleCount);
}

ptr<Pipeline> Device::createPipeline(ptr<Pass> pPass, ptr<Shader> pShader, const PipelineDesc& desc)
{
    return make_ptr<Pipeline>(shared_from_this(), pPass, pShader, desc);
}

ptr<ComputePipeline> Device::createComputePipeline(ptr<Shader> pShader, const ComputePipelineDesc& desc)
{
    return make_ptr<ComputePipeline>(shared_from_this(), pShader, desc);
}

ptr<RayTracingPipeline> Device::createRayTracingPipeline(ptr<Shader> pShader, const RayTracingPipelineDesc& desc)
{
    return make_ptr<RayTracingPipeline>(shared_from_this(), pShader, desc);
}

ptr<RenderGraph> Device::createRenderGraph()
{
    return make_ptr<RenderGraph>(shared_from_this());
}

ptr<Scene> Device::createScene()
{
    return make_ptr<Scene>(shared_from_this());
}

ptr<Shader> Device::createShader(const std::vector<ShaderDesc>& desc)
{
    return make_ptr<Shader>(shared_from_this(), desc);
}

ptr<Swapchain> Device::createSwapchain()
{
    if (isHeadless()) {
        Log::Error("A headless device has no surface and cannot create a swapchain");
        return nullptr;
    }

    return make_ptr<Swapchain>(shared_from_this());
}

ptr<Texture> Device::createTextureFromFile(TextureType type, VkFormat format, const std::filesystem::path& path,
                                           bool mipmaps)
{
    return make_ptr<Texture>(shared_from_this(), type, format, path, mipmaps);
}

ptr<Texture> Device::createTextureFromBuffer(TextureType type, VkFormat format, const void* pData, uint32_t width,
                                             uint32_t height, uint32_t depth, uint32_t bytesPerPixel, bool mipmaps)
{
    return make_ptr<Texture>(shared_from_this(), type, format, pData, width, height, depth, bytesPerPixel, mipmaps);
}

ptr<Texture> Device::createTextureFromImage(ptr<Image> pImage, bool mipmaps)
{
    return make_ptr<Texture>(shared_from_this(), pImage, mipmaps);
}
