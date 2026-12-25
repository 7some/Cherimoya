// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <memory>

#include "common/dynamic_library.h"
#include "core/frontend/graphics_context.h"

namespace Vulkan {

std::shared_ptr<Common::DynamicLibrary> OpenLibrary(
    [[maybe_unused]] Core::Frontend::GraphicsContext* context = nullptr);

/// Adds or removes the implicit-layer exclusion from VK_LOADER_LAYERS_DISABLE for this process.
/// Only a token added by this call is removed again.
void SetImplicitLayersDisabled(bool disabled);

} // namespace Vulkan
