#pragma once
#include <cstdint>

namespace TitanMetal
{
// A CAMetalDrawable is a presentation target. The attack smear needs a readable
// texture, even at default brightness with no aspect ratio conversion.
constexpr bool needsIntermediate(bool displayTransform, bool titanActive)
{
    return displayTransform || titanActive;
}

// The fight can begin after a command list has already selected its target.
// Never blit from a drawable, the suspended-window placeholder, or a stale
// intermediate from before a resize. Only this frame's smear is optional.
template<class Texture>
constexpr const Texture* attackSource(const Texture* active, const Texture* intermediate,
    std::uint32_t width, std::uint32_t height, std::uint32_t storedWidth, std::uint32_t storedHeight)
{
    return active && active == intermediate && width && height &&
           width == storedWidth && height == storedHeight ? intermediate : nullptr;
}
}
