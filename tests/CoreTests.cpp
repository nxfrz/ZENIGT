#include <string>
#include <vector>
#include "TestUtil.h"
#include "core/Application.h"
#include "core/Engine.h"
#include "core/Logger.h"
#include "core/Time.h"
#include "input/InputActions.h"
#include "input/InputManager.h"

using namespace zenigh;

struct TestApp : Application {
    int updates = 0, shutdowns = 0;
    void OnUpdate(double) override { ++updates; }
    void OnShutdown() override { ++shutdowns; }
};

struct FailingApp : Application {
    bool OnInit() override { return false; }
};

static void TestLogger() {
    std::vector<std::string> got;
    Logger::SetMinLevel(LogLevel::Warn);
    Logger::SetSink([&](LogLevel, std::string_view m) { got.emplace_back(m); });
    Logger::Info("ignoré");
    Logger::Warn("a");
    Logger::Error("b");
    CHECK(got.size() == 2 && got[0] == "a" && got[1] == "b");
    Logger::SetSink({});
    Logger::SetMinLevel(LogLevel::Info);
}

static void TestTime() {
    Time t(0.01, 0.25);
    t.TickManual(0.035);
    int steps = 0;
    while (t.ConsumeFixedStep()) ++steps;
    CHECK(steps == 3);
    CHECK(t.Alpha() > 0.49 && t.Alpha() < 0.51);
    t.TickManual(10.0);               // borné à 0.25
    CHECK(t.TotalTime() < 0.30);
    CHECK(t.TickManual(-1.0) == 0.0);
}

static void TestApplication() {
    TestApp app;
    CHECK(app.Run(5) == 0);
    CHECK(app.updates == 5);
    CHECK(app.shutdowns == 1);
    FailingApp bad;
    CHECK(bad.Run(5) == 1);
}

static void TestEngine() {
    Engine e;
    CHECK(!e.IsInitialized());
    CHECK(e.Initialize());
    CHECK(e.IsInitialized());
    e.Shutdown();
    CHECK(!e.IsInitialized());
    CHECK(std::string(Engine::Version()).size() > 0);
}

static void TestInput() {
    InputManager in;
    in.SetKey(32, true);
    CHECK(in.IsDown(32) && in.WasPressed(32));
    in.BeginFrame();
    CHECK(in.IsDown(32) && !in.WasPressed(32));
    in.SetKey(32, false);
    CHECK(!in.IsDown(32) && in.WasReleased(32));
    ActionMap map;
    map.Bind("jump", 32);
    CHECK(!map.IsActive("jump", in));
    in.SetKey(32, true);
    CHECK(map.IsActive("jump", in));
    CHECK(!map.IsActive("inconnue", in));
}

int main() {
    TestLogger(); TestTime(); TestApplication(); TestEngine(); TestInput();
    return testutil::Finish("CoreTests");
}
