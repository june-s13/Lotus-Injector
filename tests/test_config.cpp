#include "lotus/core/Config.hpp"

#include <gtest/gtest.h>

using namespace lotus;

TEST(Config, RoundTripsAllFields) {
    Settings original;
    original.themeName = "Dracula";
    original.uiScale = 1.25f;
    original.closeAfterInject = true;
    original.confirmBeforeInject = true;
    original.verboseLogging = true;
    original.authorizationAccepted = true;
    original.lastDllDirectory = R"(C:\payloads)";

    DllProfile profile;
    profile.name = "Game Overlay";
    profile.dllPaths = {R"(C:\a.dll)", R"(C:\b.dll)"};
    profile.targetProcessName = "game.exe";
    profile.method = InjectionMethod::ManualMap;
    profile.options.eraseHeaders = true;
    profile.options.callEntryPoint = false;
    profile.options.timeoutMs = 5000;
    original.profiles.push_back(profile);
    original.activeProfile = "Game Overlay";

    const Settings restored = config::fromJson(config::toJson(original));

    EXPECT_EQ(restored.themeName, "Dracula");
    EXPECT_FLOAT_EQ(restored.uiScale, 1.25f);
    EXPECT_TRUE(restored.closeAfterInject);
    EXPECT_TRUE(restored.confirmBeforeInject);
    EXPECT_TRUE(restored.verboseLogging);
    EXPECT_TRUE(restored.authorizationAccepted);
    EXPECT_EQ(restored.lastDllDirectory, R"(C:\payloads)");

    ASSERT_EQ(restored.profiles.size(), 1u);
    const auto& p = restored.profiles.front();
    EXPECT_EQ(p.name, "Game Overlay");
    ASSERT_EQ(p.dllPaths.size(), 2u);
    EXPECT_EQ(p.dllPaths[1], R"(C:\b.dll)");
    EXPECT_EQ(p.targetProcessName, "game.exe");
    EXPECT_EQ(p.method, InjectionMethod::ManualMap);
    EXPECT_TRUE(p.options.eraseHeaders);
    EXPECT_FALSE(p.options.callEntryPoint);
    EXPECT_EQ(p.options.timeoutMs, 5000u);
    EXPECT_EQ(restored.activeProfile, "Game Overlay");
}

TEST(Config, CorruptJsonYieldsDefaults) {
    const Settings restored = config::fromJson("this is not json {{{");
    EXPECT_EQ(restored.themeName, "Lotus");
    EXPECT_FALSE(restored.authorizationAccepted);
    EXPECT_TRUE(restored.profiles.empty());
}

TEST(Config, UnknownMethodIdFallsBackSafely) {
    // A profile referencing an unknown method id should default, not crash.
    const char* json = R"({"profiles":[{"name":"x","method":"bogus-method"}]})";
    const Settings restored = config::fromJson(json);
    ASSERT_EQ(restored.profiles.size(), 1u);
    EXPECT_EQ(restored.profiles[0].method, InjectionMethod::CreateRemoteThread);
}
