#pragma once

#ifndef ZENIGH_VERSION
#define ZENIGH_VERSION "0.1.0"
#endif

namespace zenigh {

class Engine {
public:
    bool Initialize();
    void Shutdown();
    bool IsInitialized() const noexcept { return m_initialized; }
    static const char* Version() noexcept { return ZENIGH_VERSION; }

private:
    bool m_initialized = false;
};

} // namespace zenigh
