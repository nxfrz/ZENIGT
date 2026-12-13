// Application Android minimale (NativeActivity, sans glue) : initialise le moteur et le journalise.
// Le rendu Vulkan n'est pas encore implemente (voir docs/ROADMAP.md).
#include <android/log.h>
#include <android/native_activity.h>
#include "core/Engine.h"

static zenigh::Engine g_engine;

extern "C" void ANativeActivity_onCreate(ANativeActivity* activity, void*, size_t) {
    const bool ok = g_engine.Initialize();
    __android_log_print(ANDROID_LOG_INFO, "ZENIGH", "Moteur %s, initialisation : %s",
                        zenigh::Engine::Version(), ok ? "OK" : "ECHEC");
    (void)activity;
}
