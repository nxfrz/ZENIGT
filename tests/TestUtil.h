#pragma once
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <string>

namespace testutil {

inline int& Failures() { static int f = 0; return f; }

inline std::filesystem::path MakeTempDir(const std::string& tag) {
    auto p = std::filesystem::temp_directory_path() /
             ("zenigh_" + tag + "_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(p);
    return p;
}

inline int Finish(const char* name) {
    if (Failures()) { std::printf("%s : %d échec(s)\n", name, Failures()); return 1; }
    std::printf("%s : OK\n", name);
    return 0;
}

} // namespace testutil

#define CHECK(c) do { if (!(c)) { std::printf("ECHEC %s:%d  %s\n", __FILE__, __LINE__, #c); ++testutil::Failures(); } } while (0)
