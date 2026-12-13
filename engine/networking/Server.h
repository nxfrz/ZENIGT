#pragma once
#include <cstdint>

namespace zenigh {

struct ServerConfig {
    std::uint16_t port = 7777;
    std::uint32_t maxClients = 16;
};

} // namespace zenigh
