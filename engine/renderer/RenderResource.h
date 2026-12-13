#pragma once
#include <cstdint>

namespace zenigh {

enum class RenderResourceType { Buffer, Texture, Shader };

struct RenderResourceId {
    std::uint32_t id = 0;
    RenderResourceType type = RenderResourceType::Buffer;
    bool IsValid() const noexcept { return id != 0; }
};

} // namespace zenigh
