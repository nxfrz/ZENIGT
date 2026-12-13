#pragma once
#include <cstdint>

namespace zenigh {

// Poignée typée ; id == 0 signifie « invalide ».
template <class Tag>
struct ResourceHandle {
    std::uint32_t id = 0;
    bool IsValid() const noexcept { return id != 0; }
    friend bool operator==(const ResourceHandle&, const ResourceHandle&) = default;
};

} // namespace zenigh
