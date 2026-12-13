#pragma once
#include <cstdint>
#include <string>

namespace zenigh {

struct ClientConfig {
    std::string host = "127.0.0.1";
    std::uint16_t port = 7777;
};

} // namespace zenigh
