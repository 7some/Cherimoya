// SPDX-FileCopyrightText: Copyright 2026 Eden Emulator Project
// SPDX-License-Identifier: GPL-3.0-or-later

// SPDX-License-Identifier: GPL-2.0-or-later

#include <utility>
#include <vector>

#include "qt_common/qt_common.h"

#include "common/dynamic_library.h"
#include "common/logging.h"
#include "qt_common/util/vk.h"
#include "video_core/fsr4_support.h"
#include "video_core/vulkan_common/vulkan_device.h"
#include "video_core/vulkan_common/vulkan_instance.h"
#include "video_core/vulkan_common/vulkan_library.h"
#include "video_core/vulkan_common/vulkan_surface.h"
#include "video_core/vulkan_common/vulkan_wrapper.h"
#include "vulkan/vulkan_core.h"

class QWindow;

namespace VkDeviceInfo {
namespace {
std::string ReadableVersion(u32 version) {
    return fmt::format("{}.{}.{}", VK_VERSION_MAJOR(version), VK_VERSION_MINOR(version),
                       VK_VERSION_PATCH(version));
}

std::string DriverVersionString(VkDriverId driver_id, u32 version) {
    if (driver_id == VK_DRIVER_ID_NVIDIA_PROPRIETARY) {
        return fmt::format("{}.{}.{}.{}", (version >> 22) & 0x3ff, (version >> 14) & 0xff,
                           (version >> 6) & 0xff, version & 0x3f);
    }
    if (driver_id == VK_DRIVER_ID_INTEL_PROPRIETARY_WINDOWS) {
        return fmt::format("{}.{}", version >> 14, version & 0x3fff);
    }
    return ReadableVersion(version);
}
} // namespace

Record::Record(std::string_view name_, const std::vector<VkPresentModeKHR>& vsync_modes_,
               bool has_broken_compute_, bool fsr4_capable_, std::string device_name_,
               std::string driver_name_, std::string driver_info_, std::string driver_version_,
               std::string api_version_)
    : name{name_}, vsync_support{vsync_modes_}, has_broken_compute{has_broken_compute_},
      fsr4_capable{fsr4_capable_}, device_name{std::move(device_name_)},
      driver_name{std::move(driver_name_)}, driver_info{std::move(driver_info_)},
      driver_version{std::move(driver_version_)}, api_version{std::move(api_version_)} {}

Record::~Record() = default;

void PopulateRecords(std::vector<Record>& records, QWindow* window) try {
    using namespace Vulkan;

    // Create a test window with a Vulkan surface type for checking present modes.
    QWindow test_window(window);
    test_window.setSurfaceType(QWindow::VulkanSurface);
    test_window.create();
    auto wsi = QtCommon::GetWindowSystemInfo(&test_window);

    vk::InstanceDispatch dld;
    const auto library = OpenLibrary();
    const vk::Instance instance = CreateInstance(*library, dld, VK_API_VERSION_1_1, wsi.type);
    const std::vector<VkPhysicalDevice> physical_devices = instance.EnumeratePhysicalDevices();
    vk::SurfaceKHR surface = CreateSurface(instance, wsi);

    records.clear();
    records.reserve(physical_devices.size());
    for (const VkPhysicalDevice device : physical_devices) {
        const auto physical_device = vk::PhysicalDevice(device, dld);
        const std::string device_name = physical_device.GetProperties().deviceName;
        std::string name = device_name;

        const std::vector<VkPresentModeKHR> present_modes =
            physical_device.GetSurfacePresentModesKHR(*surface);

        VkPhysicalDeviceDriverProperties driver_properties{};
        driver_properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
        driver_properties.pNext = nullptr;
        VkPhysicalDeviceProperties2 properties{};
        properties.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2_KHR;
        properties.pNext = &driver_properties;
        dld.vkGetPhysicalDeviceProperties2(physical_device, &properties);

        const auto driverID = driver_properties.driverID;

        bool has_broken_compute{
            Vulkan::Device::CheckBrokenCompute(driverID, properties.properties.driverVersion)};

#if defined(__linux__) && !defined(__ANDROID__)
        VkPhysicalDeviceShaderIntegerDotProductProperties dot_properties{};
        dot_properties.sType =
            VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_INTEGER_DOT_PRODUCT_PROPERTIES;
        if (properties.properties.apiVersion >= VK_API_VERSION_1_3) {
            VkPhysicalDeviceProperties2 dot_query{};
            dot_query.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
            dot_query.pNext = &dot_properties;
            dld.vkGetPhysicalDeviceProperties2(physical_device, &dot_query);
        }
        const bool fsr4_capable = VideoCommon::IsFsr4PortGpu(
            properties.properties.vendorID, properties.properties.deviceID,
            driverID == VK_DRIVER_ID_MESA_RADV,
            dot_properties.integerDotProduct4x8BitPackedMixedSignednessAccelerated != VK_FALSE);
#else
        const bool fsr4_capable = VideoCommon::IsFsr4CapableGpu(
            properties.properties.vendorID, driverID == VK_DRIVER_ID_AMD_PROPRIETARY, name);
#endif

        std::string driver_string = Vulkan::vk::GetDriverName(driver_properties);

        if (driver_string.empty())
            driver_string = "Unknown";

        std::string driver_name = driver_properties.driverName;
        if (driver_name.empty()) {
            driver_name = driver_string;
        }
        const std::string driver_info = driver_properties.driverInfo;
        const std::string driver_version =
            DriverVersionString(driverID, properties.properties.driverVersion);
        const std::string api_version = ReadableVersion(properties.properties.apiVersion);

        name = fmt::format("{} ({})", name, driver_string);

        records.push_back(VkDeviceInfo::Record(name, present_modes, has_broken_compute,
                                               fsr4_capable, device_name, driver_name,
                                               driver_info, driver_version, api_version));
    }
} catch (const Vulkan::vk::Exception& exception) {
    LOG_ERROR(Frontend, "Failed to enumerate devices with error: {}", exception.what());
}

} // namespace VkDeviceInfo
