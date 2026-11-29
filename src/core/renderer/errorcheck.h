#pragma once
#include <print>
#include <source_location>
#include "vulkan/vk_enum_string_helper.h"

namespace Lumos
{
// #define VK_CHECK(x) VkCheck((x), #x)

    inline bool VkCheck(VkResult result, std::source_location location = std::source_location::current())
    {
        if (result != VK_SUCCESS)
        {
            std::println("{}:{} ({}): {}", location.file_name(), location.line(),
                    location.function_name(), string_VkResult(result));
            return false;
        }
        return true;
    }
} //namespace Lumos
