#include "vkcore.h"
#include "assets.h"

static VKAPI_ATTR VkBool32 VKAPI_CALL debug_cb(VkDebugUtilsMessageSeverityFlagBitsEXT sev,
                                               VkDebugUtilsMessageTypeFlagsEXT type,
                                               const VkDebugUtilsMessengerCallbackDataEXT *data, void *user) {
    if (sev >= VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT)
        fprintf(stderr, "[vulkan] %s\n", data->pMessage);
    return VK_FALSE;
}

static bool has_layer(const char *name) {
    uint32_t n = 0;
    vkEnumerateInstanceLayerProperties(&n, NULL);
    VkLayerProperties *props = (VkLayerProperties *)malloc(sizeof(VkLayerProperties) * (n ? n : 1));
    vkEnumerateInstanceLayerProperties(&n, props);
    bool found = false;
    for (uint32_t i = 0; i < n; ++i)
        if (strcmp(props[i].layerName, name) == 0) found = true;
    free(props);
    return found;
}

static bool has_instance_ext(const char *name) {
    uint32_t n = 0;
    vkEnumerateInstanceExtensionProperties(NULL, &n, NULL);
    VkExtensionProperties *props = (VkExtensionProperties *)malloc(sizeof(VkExtensionProperties) * (n ? n : 1));
    vkEnumerateInstanceExtensionProperties(NULL, &n, props);
    bool found = false;
    for (uint32_t i = 0; i < n; ++i)
        if (strcmp(props[i].extensionName, name) == 0) found = true;
    free(props);
    return found;
}

static void create_instance(VkCore *vk, bool validation, bool headless) {
    const char *exts[16];
    uint32_t n = 0;
    if (!headless) {
        uint32_t glfwCount = 0;
        const char **glfwExts = glfwGetRequiredInstanceExtensions(&glfwCount);
        if (!glfwExts) fatal("GLFW reports no Vulkan surface support");
        for (uint32_t i = 0; i < glfwCount && n < 14; ++i) exts[n++] = glfwExts[i];
        /* the HDR colour spaces (HDR10 / scRGB) a surface can offer */
        vk->colorspaceExt = vk->hdrWant && has_instance_ext(VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);
        if (vk->colorspaceExt) exts[n++] = VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME;
    }

    const char *layer = "VK_LAYER_KHRONOS_validation";
    bool useLayer = validation && has_layer(layer);
    if (validation && !useLayer) fprintf(stderr, "Validation requested but %s is not installed\n", layer);
    if (useLayer) exts[n++] = VK_EXT_DEBUG_UTILS_EXTENSION_NAME;

    VkApplicationInfo app = { VK_STRUCTURE_TYPE_APPLICATION_INFO };
    app.pApplicationName = "NeonCity";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci = { VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO };
    ci.pApplicationInfo = &app;
    ci.enabledExtensionCount = n;
    ci.ppEnabledExtensionNames = exts;
    if (useLayer) { ci.enabledLayerCount = 1; ci.ppEnabledLayerNames = &layer; }
    VK_CHECK(vkCreateInstance(&ci, NULL, &vk->instance));
    volkLoadInstance(vk->instance);

    if (useLayer) {
        VkDebugUtilsMessengerCreateInfoEXT di = { VK_STRUCTURE_TYPE_DEBUG_UTILS_MESSENGER_CREATE_INFO_EXT };
        di.messageSeverity = VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT;
        di.messageType = VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT | VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
                         VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT;
        di.pfnUserCallback = debug_cb;
        VK_CHECK(vkCreateDebugUtilsMessengerEXT(vk->instance, &di, NULL, &vk->messenger));
    }
}

static int score_device(VkCore *vk, VkPhysicalDevice pd, uint32_t *familyOut) {
    VkPhysicalDeviceProperties p;
    vkGetPhysicalDeviceProperties(pd, &p);
    if (p.apiVersion < VK_API_VERSION_1_3) return -1;

    VkPhysicalDeviceVulkan13Features f13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    VkPhysicalDeviceFeatures2 f2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    f2.pNext = &f13;
    vkGetPhysicalDeviceFeatures2(pd, &f2);
    if (!f13.dynamicRendering || !f13.synchronization2) return -1;

    uint32_t qn = 0;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qn, NULL);
    VkQueueFamilyProperties qp[32];
    if (qn > 32) qn = 32;
    vkGetPhysicalDeviceQueueFamilyProperties(pd, &qn, qp);
    for (uint32_t i = 0; i < qn; ++i) {
        VkBool32 present = vk->surface ? VK_FALSE : VK_TRUE;   /* headless: nothing to present to */
        if (vk->surface) vkGetPhysicalDeviceSurfaceSupportKHR(pd, i, vk->surface, &present);
        VkQueueFlags need = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
        if ((qp[i].queueFlags & need) == need && present) {
            *familyOut = i;
            return p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU ? 100 : 10;
        }
    }
    return -1;
}

static void pick_device(VkCore *vk) {
    uint32_t n = 0;
    vkEnumeratePhysicalDevices(vk->instance, &n, NULL);
    if (!n) fatal("no Vulkan devices found");
    VkPhysicalDevice devs[16];
    if (n > 16) n = 16;
    vkEnumeratePhysicalDevices(vk->instance, &n, devs);
    int best = -1;
    for (uint32_t i = 0; i < n; ++i) {
        uint32_t fam;
        int s = score_device(vk, devs[i], &fam);
        if (s > best) { best = s; vk->phys = devs[i]; vk->queueFamily = fam; }
    }
    if (best < 0) fatal(vk->surface ? "no GPU with Vulkan 1.3 (dynamic rendering + synchronization2) and presentation support"
                                    : "no GPU with Vulkan 1.3 (dynamic rendering + synchronization2)");
    vkGetPhysicalDeviceProperties(vk->phys, &vk->props);
    vkGetPhysicalDeviceMemoryProperties(vk->phys, &vk->memProps);

    VkSampleCountFlags counts = vk->props.limits.framebufferColorSampleCounts & vk->props.limits.framebufferDepthSampleCounts;
    vk->msaa = (counts & VK_SAMPLE_COUNT_4_BIT) ? VK_SAMPLE_COUNT_4_BIT :
               (counts & VK_SAMPLE_COUNT_2_BIT) ? VK_SAMPLE_COUNT_2_BIT : VK_SAMPLE_COUNT_1_BIT;
    printf("GPU: %s (MSAA x%d)\n", vk->props.deviceName, (int)vk->msaa);
}

static bool has_device_ext(VkPhysicalDevice pd, const char *name) {
    uint32_t n = 0;
    vkEnumerateDeviceExtensionProperties(pd, NULL, &n, NULL);
    VkExtensionProperties *props = (VkExtensionProperties *)malloc(sizeof(VkExtensionProperties) * (n ? n : 1));
    vkEnumerateDeviceExtensionProperties(pd, NULL, &n, props);
    bool found = false;
    for (uint32_t i = 0; i < n; ++i)
        if (strcmp(props[i].extensionName, name) == 0) found = true;
    free(props);
    return found;
}

static void create_device(VkCore *vk, bool wantRt) {
    VkPhysicalDeviceFeatures supported;
    vkGetPhysicalDeviceFeatures(vk->phys, &supported);
    vk->mdi = supported.multiDrawIndirect && supported.drawIndirectFirstInstance;

    /* Ray queries: everything ray-traced shadows need, or none of it. */
    VkPhysicalDeviceRayQueryFeaturesKHR rqHave = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
    VkPhysicalDeviceAccelerationStructureFeaturesKHR asHave = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR };
    VkPhysicalDeviceVulkan12Features f12Have = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    asHave.pNext = &rqHave;
    f12Have.pNext = &asHave;
    VkPhysicalDeviceFeatures2 haveAll = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    haveAll.pNext = &f12Have;
    bool rtExts = has_device_ext(vk->phys, VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME) &&
                  has_device_ext(vk->phys, VK_KHR_RAY_QUERY_EXTENSION_NAME) &&
                  has_device_ext(vk->phys, VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME);
    if (rtExts) vkGetPhysicalDeviceFeatures2(vk->phys, &haveAll);
    vk->rt = wantRt && rtExts && asHave.accelerationStructure && rqHave.rayQuery && f12Have.bufferDeviceAddress;
    if (vk->rt) {
        vk->asProps.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_PROPERTIES_KHR;
        VkPhysicalDeviceProperties2 p2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 };
        p2.pNext = &vk->asProps;
        vkGetPhysicalDeviceProperties2(vk->phys, &p2);
    }
    printf("Ray-traced shadows: %s\n", vk->rt ? "on" : wantRt ? "off (the GPU has no ray queries)" : "off (--noshadows)");

    /* The screens' adverts (adverts.c): block-compressed frames, an image per advert picked per screen. */
    VkPhysicalDeviceVulkan12Features f12Idx = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    VkPhysicalDeviceFeatures2 idxAll = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    idxAll.pNext = &f12Idx;
    vkGetPhysicalDeviceFeatures2(vk->phys, &idxAll);
    vk->adverts = supported.textureCompressionBC && f12Idx.shaderSampledImageArrayNonUniformIndexing;

    float prio = 1.0f;
    VkDeviceQueueCreateInfo qi = { VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO };
    qi.queueFamilyIndex = vk->queueFamily;
    qi.queueCount = 1;
    qi.pQueuePriorities = &prio;

    VkPhysicalDeviceRayQueryFeaturesKHR rq = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_RAY_QUERY_FEATURES_KHR };
    rq.rayQuery = VK_TRUE;
    VkPhysicalDeviceAccelerationStructureFeaturesKHR as = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_ACCELERATION_STRUCTURE_FEATURES_KHR };
    as.accelerationStructure = VK_TRUE;
    as.pNext = &rq;
    VkPhysicalDeviceVulkan12Features f12 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES };
    f12.bufferDeviceAddress = vk->rt ? VK_TRUE : VK_FALSE;
    f12.shaderSampledImageArrayNonUniformIndexing = f12Idx.shaderSampledImageArrayNonUniformIndexing;   /* city.frag declares it (required in Vulkan 1.3) */
    f12.pNext = vk->rt ? &as : NULL;
    VkPhysicalDeviceVulkan13Features f13 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES };
    f13.dynamicRendering = VK_TRUE;
    f13.synchronization2 = VK_TRUE;
    f13.shaderDemoteToHelperInvocation = VK_TRUE;   /* city.frag's discards (required in Vulkan 1.3) */
    f13.pNext = &f12;
    VkPhysicalDeviceFeatures2 f2 = { VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2 };
    f2.pNext = &f13;
    f2.features.multiDrawIndirect = vk->mdi ? VK_TRUE : VK_FALSE;
    f2.features.drawIndirectFirstInstance = vk->mdi ? VK_TRUE : VK_FALSE;
    f2.features.samplerAnisotropy = supported.samplerAnisotropy;
    f2.features.dualSrcBlend = supported.dualSrcBlend;   /* the office floors' coloured glass (office_gpu.c) */
    vk->dualBlend = supported.dualSrcBlend;
    f2.features.textureCompressionBC = vk->adverts ? VK_TRUE : VK_FALSE;
    f2.features.shaderStorageImageExtendedFormats = supported.shaderStorageImageExtendedFormats;   /* rg16f, rg32ui: the light probes', the shadow rays' */
    f2.features.fragmentStoresAndAtomics = supported.fragmentStoresAndAtomics;   /* city.frag counts the interior modules drawn near the eye */

    bool swap = vk->surface != VK_NULL_HANDLE;   /* headless devices have no swapchain */
    const char *exts[6];
    uint32_t en = 0;
    if (swap) exts[en++] = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    if (vk->rt) {
        exts[en++] = VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME;
        exts[en++] = VK_KHR_RAY_QUERY_EXTENSION_NAME;
        exts[en++] = VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME;
    }
    /* the HDR display's mastering metadata (optional: without it the display assumes its own) */
    vk->hdrMetadataExt = swap && vk->colorspaceExt && has_device_ext(vk->phys, VK_EXT_HDR_METADATA_EXTENSION_NAME);
    if (vk->hdrMetadataExt) exts[en++] = VK_EXT_HDR_METADATA_EXTENSION_NAME;
    VkDeviceCreateInfo ci = { VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO };
    ci.pNext = &f2;
    ci.queueCreateInfoCount = 1;
    ci.pQueueCreateInfos = &qi;
    ci.enabledExtensionCount = en;
    ci.ppEnabledExtensionNames = exts;
    VK_CHECK(vkCreateDevice(vk->phys, &ci, NULL, &vk->device));
    volkLoadDevice(vk->device);
    vkGetDeviceQueue(vk->device, vk->queueFamily, 0, &vk->queue);
}

#define PIPELINE_CACHE_FILE "pipeline.cache"
#define PIPELINE_CACHE_MAX  (512u << 20)   /* bigger than this, it has gathered too many stale shaders: started afresh */

/* The pipeline cache, from the last run's if it was made by this device and driver (the header's
 * vendor, device and cache UUID; the driver checks again and ignores what it can't use). */
static void pipeline_cache_load(VkCore *vk) {
    char path[1024];
    exe_file(PIPELINE_CACHE_FILE, path);
    void *data = NULL;
    size_t size = 0;
    FILE *f = fopen(path, "rb");
    if (f) {
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (n >= 32 && (unsigned long)n <= PIPELINE_CACHE_MAX && (data = malloc((size_t)n)) && fread(data, 1, (size_t)n, f) == (size_t)n) {
            const uint8_t *h = (const uint8_t *)data;
            uint32_t len, version, vendor, device;
            memcpy(&len, h, 4); memcpy(&version, h + 4, 4); memcpy(&vendor, h + 8, 4); memcpy(&device, h + 12, 4);
            if (len >= 32 && version == VK_PIPELINE_CACHE_HEADER_VERSION_ONE && vendor == vk->props.vendorID &&
                device == vk->props.deviceID && memcmp(h + 16, vk->props.pipelineCacheUUID, VK_UUID_SIZE) == 0)
                size = (size_t)n;
        }
        fclose(f);
    }
    VkPipelineCacheCreateInfo ci = { VK_STRUCTURE_TYPE_PIPELINE_CACHE_CREATE_INFO };
    ci.initialDataSize = size;
    ci.pInitialData = size ? data : NULL;
    VK_CHECK(vkCreatePipelineCache(vk->device, &ci, NULL, &vk->pipelineCache));
    vk->pipelineCacheLoaded = size;
    free(data);
}

void vk_pipeline_cache_save(VkCore *vk) {
    if (!vk->pipelineCache) return;
    size_t size = 0;
    if (vkGetPipelineCacheData(vk->device, vk->pipelineCache, &size, NULL) != VK_SUCCESS || size == vk->pipelineCacheLoaded) return;
    void *data = malloc(size);
    if (!data) return;
    if (vkGetPipelineCacheData(vk->device, vk->pipelineCache, &size, data) == VK_SUCCESS) {
        /* through a temporary file, so another instance never reads half of one */
        char path[1024], tmp[1060];
        exe_file(PIPELINE_CACHE_FILE, path);
        snprintf(tmp, sizeof(tmp), "%s.%u.tmp", path, (unsigned)(uintptr_t)vk);
        FILE *f = fopen(tmp, "wb");
        bool ok = f && fwrite(data, 1, size, f) == size;
        if (f) ok = fclose(f) == 0 && ok;
        remove(path);
        if (!ok || rename(tmp, path) != 0) remove(tmp);
        else vk->pipelineCacheLoaded = size;
    }
    free(data);
}

void vk_init(VkCore *vk, GLFWwindow *window, bool validation, bool rt, float hdrPaper, float hdrPeak) {
    memset(vk, 0, sizeof(*vk));
    vk->window = window;
    vk->hdrWant = hdrPaper > 0.0f;
    vk->paperWhite = vk->hdrWant ? hdrPaper : 80.0f;
    vk->peak = vk->hdrWant ? (hdrPeak > hdrPaper ? hdrPeak : hdrPaper) : 80.0f;
    VK_CHECK(volkInitialize());
    create_instance(vk, validation, false);
    VK_CHECK(glfwCreateWindowSurface(vk->instance, window, NULL, &vk->surface));
    pick_device(vk);
    create_device(vk, rt);
    pipeline_cache_load(vk);
    vk_create_swapchain(vk);
}

void vk_init_headless(VkCore *vk, bool validation, bool rt) {
    memset(vk, 0, sizeof(*vk));
    VK_CHECK(volkInitialize());
    create_instance(vk, validation, true);
    pick_device(vk);
    create_device(vk, rt);
}

void vk_create_swapchain(VkCore *vk) {
    VkSurfaceCapabilitiesKHR caps;
    VK_CHECK(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(vk->phys, vk->surface, &caps));

    uint32_t fn = 0;
    vkGetPhysicalDeviceSurfaceFormatsKHR(vk->phys, vk->surface, &fn, NULL);
    VkSurfaceFormatKHR fmts[64];
    if (fn > 64) fn = 64;
    vkGetPhysicalDeviceSurfaceFormatsKHR(vk->phys, vk->surface, &fn, fmts);
    VkSurfaceFormatKHR chosen = fmts[0];
    for (uint32_t i = 0; i < fn; ++i)
        if ((fmts[i].format == VK_FORMAT_B8G8R8A8_SRGB || fmts[i].format == VK_FORMAT_R8G8B8A8_SRGB) &&
            fmts[i].colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) { chosen = fmts[i]; break; }
    /* HDR (--hdr): HDR10 first (what the display takes natively), else scRGB (Windows converts it). */
    int display = DISPLAY_SDR;
    if (vk->hdrWant && vk->colorspaceExt) {
        for (uint32_t i = 0; i < fn && display == DISPLAY_SDR; ++i)
            if ((fmts[i].format == VK_FORMAT_A2B10G10R10_UNORM_PACK32 || fmts[i].format == VK_FORMAT_A2R10G10B10_UNORM_PACK32) &&
                fmts[i].colorSpace == VK_COLOR_SPACE_HDR10_ST2084_EXT) { chosen = fmts[i]; display = DISPLAY_HDR10; }
        for (uint32_t i = 0; i < fn && display == DISPLAY_SDR; ++i)
            if (fmts[i].format == VK_FORMAT_R16G16B16A16_SFLOAT && fmts[i].colorSpace == VK_COLOR_SPACE_EXTENDED_SRGB_LINEAR_EXT) {
                chosen = fmts[i]; display = DISPLAY_SCRGB;
            }
    }
    if (vk->hdrWant && vk->swapFormat == VK_FORMAT_UNDEFINED) {   /* the first swapchain: say what the display gave */
        if (display == DISPLAY_SDR) {
            printf("Display: SDR (--hdr asked for, but the surface offers no HDR10 or scRGB format%s; formats offered:",
                   vk->colorspaceExt ? ": is Windows' HDR switch on for this display?" : ", and the driver lacks " VK_EXT_SWAPCHAIN_COLOR_SPACE_EXTENSION_NAME);
            for (uint32_t i = 0; i < fn; ++i) printf(" %d/%d", (int)fmts[i].format, (int)fmts[i].colorSpace);
            printf(")\n");
        } else {
            printf("Display: %s, white paper at %.0f nits, peak %.0f nits%s\n", display == DISPLAY_HDR10 ? "HDR10 (PQ, BT.2020)" : "scRGB (linear, fp16)",
                   vk->paperWhite, vk->peak, vk->hdrMetadataExt ? "" : " (no HDR metadata extension)");
        }
    }
    vk->formatChanged = vk->swapFormat != VK_FORMAT_UNDEFINED && vk->swapFormat != chosen.format;
    vk->display = display;

    uint32_t pn = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(vk->phys, vk->surface, &pn, NULL);
    VkPresentModeKHR modes[16];
    if (pn > 16) pn = 16;
    vkGetPhysicalDeviceSurfacePresentModesKHR(vk->phys, vk->surface, &pn, modes);
    VkPresentModeKHR mode = VK_PRESENT_MODE_FIFO_KHR;
    for (uint32_t i = 0; i < pn; ++i) if (modes[i] == VK_PRESENT_MODE_MAILBOX_KHR) mode = modes[i];

    VkExtent2D ext = caps.currentExtent;
    if (ext.width == UINT32_MAX) {
        int w, h;
        glfwGetFramebufferSize(vk->window, &w, &h);
        ext.width = (uint32_t)w; ext.height = (uint32_t)h;
    }
    uint32_t count = caps.minImageCount + 1;
    if (caps.maxImageCount && count > caps.maxImageCount) count = caps.maxImageCount;
    if (count > MAX_SWAP_IMAGES) count = MAX_SWAP_IMAGES;

    VkSwapchainCreateInfoKHR ci = { VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR };
    ci.surface = vk->surface;
    ci.minImageCount = count;
    ci.imageFormat = chosen.format;
    ci.imageColorSpace = chosen.colorSpace;
    ci.imageExtent = ext;
    ci.imageArrayLayers = 1;
    ci.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT |
                    (caps.supportedUsageFlags & VK_IMAGE_USAGE_TRANSFER_SRC_BIT);   /* screenshots */
    ci.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.preTransform = caps.currentTransform;
    ci.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
    ci.presentMode = mode;
    ci.clipped = VK_TRUE;
    VK_CHECK(vkCreateSwapchainKHR(vk->device, &ci, NULL, &vk->swapchain));
    vk->swapFormat = chosen.format;
    vk->extent = ext;
    if (display != DISPLAY_SDR && vk->hdrMetadataExt) {
        /* What the frames hold: mastered in BT.2020's primaries and D65, at most the peak, the frame's
         * average about white paper. */
        VkHdrMetadataEXT md = { VK_STRUCTURE_TYPE_HDR_METADATA_EXT };
        md.displayPrimaryRed   = (VkXYColorEXT){ 0.708f, 0.292f };
        md.displayPrimaryGreen = (VkXYColorEXT){ 0.170f, 0.797f };
        md.displayPrimaryBlue  = (VkXYColorEXT){ 0.131f, 0.046f };
        md.whitePoint          = (VkXYColorEXT){ 0.3127f, 0.3290f };
        md.maxLuminance = vk->peak;
        md.minLuminance = 0.0f;
        md.maxContentLightLevel = vk->peak;
        md.maxFrameAverageLightLevel = vk->paperWhite;
        vkSetHdrMetadataEXT(vk->device, 1, &vk->swapchain, &md);
    }

    vkGetSwapchainImagesKHR(vk->device, vk->swapchain, &vk->imageCount, NULL);
    if (vk->imageCount > MAX_SWAP_IMAGES) fatal("too many swapchain images");
    vkGetSwapchainImagesKHR(vk->device, vk->swapchain, &vk->imageCount, vk->images);
    VkSemaphoreCreateInfo si = { VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
    for (uint32_t i = 0; i < vk->imageCount; ++i) {
        vk->views[i] = vk_view(vk, vk->images[i], vk->swapFormat, VK_IMAGE_ASPECT_COLOR_BIT, 0, 1);
        VK_CHECK(vkCreateSemaphore(vk->device, &si, NULL, &vk->renderDone[i]));
    }
}

void vk_destroy_swapchain(VkCore *vk) {
    for (uint32_t i = 0; i < vk->imageCount; ++i) {
        vkDestroyImageView(vk->device, vk->views[i], NULL);
        vkDestroySemaphore(vk->device, vk->renderDone[i], NULL);
    }
    vkDestroySwapchainKHR(vk->device, vk->swapchain, NULL);
    vk->swapchain = VK_NULL_HANDLE;
}

void vk_shutdown(VkCore *vk) {
    if (vk->swapchain) vk_destroy_swapchain(vk);
    if (vk->pipelineCache) vkDestroyPipelineCache(vk->device, vk->pipelineCache, NULL);
    vkDestroyDevice(vk->device, NULL);
    if (vk->surface) vkDestroySurfaceKHR(vk->instance, vk->surface, NULL);
    if (vk->messenger) vkDestroyDebugUtilsMessengerEXT(vk->instance, vk->messenger, NULL);
    vkDestroyInstance(vk->instance, NULL);
}

static uint32_t find_memory(VkCore *vk, uint32_t bits, VkMemoryPropertyFlags props) {
    for (uint32_t i = 0; i < vk->memProps.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (vk->memProps.memoryTypes[i].propertyFlags & props) == props) return i;
    fatal("no suitable memory type");
    return 0;
}

Buffer vk_buffer(VkCore *vk, VkDeviceSize size, VkBufferUsageFlags usage, VkMemoryPropertyFlags props) {
    Buffer b = { 0 };
    b.size = size;
    VkBufferCreateInfo ci = { VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO };
    ci.size = size;
    ci.usage = usage;
    VK_CHECK(vkCreateBuffer(vk->device, &ci, NULL, &b.buf));
    VkMemoryRequirements req;
    vkGetBufferMemoryRequirements(vk->device, b.buf, &req);
    VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = find_memory(vk, req.memoryTypeBits, props);
    VkMemoryAllocateFlagsInfo fi = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_FLAGS_INFO };
    fi.flags = VK_MEMORY_ALLOCATE_DEVICE_ADDRESS_BIT;
    if (usage & VK_BUFFER_USAGE_SHADER_DEVICE_ADDRESS_BIT) ai.pNext = &fi;
    VK_CHECK(vkAllocateMemory(vk->device, &ai, NULL, &b.mem));
    VK_CHECK(vkBindBufferMemory(vk->device, b.buf, b.mem, 0));
    if (props & VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT)
        VK_CHECK(vkMapMemory(vk->device, b.mem, 0, VK_WHOLE_SIZE, 0, &b.mapped));
    return b;
}

VkDeviceAddress vk_buffer_address(VkCore *vk, VkBuffer b) {
    VkBufferDeviceAddressInfo ai = { VK_STRUCTURE_TYPE_BUFFER_DEVICE_ADDRESS_INFO };
    ai.buffer = b;
    return vkGetBufferDeviceAddress(vk->device, &ai);
}

void vk_buffer_destroy(VkCore *vk, Buffer *b) {
    if (!b->buf) return;
    vkDestroyBuffer(vk->device, b->buf, NULL);
    vkFreeMemory(vk->device, b->mem, NULL);
    memset(b, 0, sizeof(*b));
}

VkImageView vk_view(VkCore *vk, VkImage img, VkFormat fmt, VkImageAspectFlags aspect, uint32_t baseMip, uint32_t mipCount) {
    VkImageViewCreateInfo ci = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    ci.image = img;
    ci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ci.format = fmt;
    ci.subresourceRange.aspectMask = aspect;
    ci.subresourceRange.baseMipLevel = baseMip;
    ci.subresourceRange.levelCount = mipCount;
    ci.subresourceRange.layerCount = 1;
    VkImageView v;
    VK_CHECK(vkCreateImageView(vk->device, &ci, NULL, &v));
    return v;
}

Image vk_image(VkCore *vk, uint32_t w, uint32_t h, uint32_t mips, VkFormat fmt, VkImageUsageFlags usage,
               VkSampleCountFlagBits samples, VkImageAspectFlags aspect) {
    Image im = { 0 };
    im.fmt = fmt; im.w = w; im.h = h; im.mips = mips;
    VkImageCreateInfo ci = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent.width = w; ci.extent.height = h; ci.extent.depth = 1;
    ci.mipLevels = mips;
    ci.arrayLayers = 1;
    ci.samples = samples;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK(vkCreateImage(vk->device, &ci, NULL, &im.img));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(vk->device, im.img, &req);
    VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = find_memory(vk, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK(vkAllocateMemory(vk->device, &ai, NULL, &im.mem));
    VK_CHECK(vkBindImageMemory(vk->device, im.img, im.mem, 0));
    im.view = vk_view(vk, im.img, fmt, aspect, 0, mips);
    return im;
}

/* A 2D array of colour images, with a view of all of it. */
Image vk_image_array(VkCore *vk, uint32_t w, uint32_t h, uint32_t layers, uint32_t mips, VkFormat fmt, VkImageUsageFlags usage) {
    Image im = { 0 };
    im.fmt = fmt; im.w = w; im.h = h; im.mips = mips;
    VkImageCreateInfo ci = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent.width = w; ci.extent.height = h; ci.extent.depth = 1;
    ci.mipLevels = mips;
    ci.arrayLayers = layers;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK(vkCreateImage(vk->device, &ci, NULL, &im.img));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(vk->device, im.img, &req);
    VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = find_memory(vk, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK(vkAllocateMemory(vk->device, &ai, NULL, &im.mem));
    VK_CHECK(vkBindImageMemory(vk->device, im.img, im.mem, 0));
    VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = im.img;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    vi.format = fmt;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.levelCount = mips;
    vi.subresourceRange.layerCount = layers;
    VK_CHECK(vkCreateImageView(vk->device, &vi, NULL, &im.view));
    return im;
}

/* Single-mip 3D colour image with a 3D view. */
Image vk_image_3d(VkCore *vk, uint32_t w, uint32_t h, uint32_t d, VkFormat fmt, VkImageUsageFlags usage) {
    Image im = { 0 };
    im.fmt = fmt; im.w = w; im.h = h; im.mips = 1;
    VkImageCreateInfo ci = { VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ci.imageType = VK_IMAGE_TYPE_3D;
    ci.format = fmt;
    ci.extent.width = w; ci.extent.height = h; ci.extent.depth = d;
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK(vkCreateImage(vk->device, &ci, NULL, &im.img));
    VkMemoryRequirements req;
    vkGetImageMemoryRequirements(vk->device, im.img, &req);
    VkMemoryAllocateInfo ai = { VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    ai.allocationSize = req.size;
    ai.memoryTypeIndex = find_memory(vk, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK(vkAllocateMemory(vk->device, &ai, NULL, &im.mem));
    VK_CHECK(vkBindImageMemory(vk->device, im.img, im.mem, 0));
    VkImageViewCreateInfo vi = { VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vi.image = im.img;
    vi.viewType = VK_IMAGE_VIEW_TYPE_3D;
    vi.format = fmt;
    vi.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vi.subresourceRange.levelCount = 1;
    vi.subresourceRange.layerCount = 1;
    VK_CHECK(vkCreateImageView(vk->device, &vi, NULL, &im.view));
    return im;
}

void vk_image_destroy(VkCore *vk, Image *im) {
    if (!im->img) return;
    vkDestroyImageView(vk->device, im->view, NULL);
    vkDestroyImage(vk->device, im->img, NULL);
    vkFreeMemory(vk->device, im->mem, NULL);
    memset(im, 0, sizeof(*im));
}

VkShaderModule vk_shader(VkCore *vk, const uint32_t *code, size_t bytes) {
    VkShaderModuleCreateInfo ci = { VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    ci.codeSize = bytes;
    ci.pCode = code;
    VkShaderModule m;
    VK_CHECK(vkCreateShaderModule(vk->device, &ci, NULL, &m));
    return m;
}

void vk_image_barrier(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
                      VkImageLayout oldL, VkImageLayout newL,
                      VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                      VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess,
                      uint32_t baseMip, uint32_t mipCount) {
    VkImageMemoryBarrier2 b = { VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
    b.srcStageMask = srcStage; b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage; b.dstAccessMask = dstAccess;
    b.oldLayout = oldL; b.newLayout = newL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = aspect;
    b.subresourceRange.baseMipLevel = baseMip;
    b.subresourceRange.levelCount = mipCount;
    b.subresourceRange.layerCount = 1;
    VkDependencyInfo di = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    di.imageMemoryBarrierCount = 1;
    di.pImageMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &di);
}

void vk_memory_barrier(VkCommandBuffer cmd, VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                       VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess) {
    VkMemoryBarrier2 b = { VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
    b.srcStageMask = srcStage; b.srcAccessMask = srcAccess;
    b.dstStageMask = dstStage; b.dstAccessMask = dstAccess;
    VkDependencyInfo di = { VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    di.memoryBarrierCount = 1;
    di.pMemoryBarriers = &b;
    vkCmdPipelineBarrier2(cmd, &di);
}
