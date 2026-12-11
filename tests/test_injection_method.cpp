#include "lotus/core/InjectionMethod.hpp"
#include "lotus/core/Injector.hpp"

#include <gtest/gtest.h>
#include <set>
#include <string>

using namespace lotus;

TEST(InjectionMethodRegistry, HasSevenMethodsWithUniqueIds) {
    const auto methods = allMethods();
    EXPECT_EQ(methods.size(), 7u);

    std::set<std::string> ids;
    for (const auto& descriptor : methods) {
        EXPECT_FALSE(descriptor.id.empty());
        EXPECT_FALSE(descriptor.name.empty());
        EXPECT_FALSE(descriptor.summary.empty());
        ids.emplace(descriptor.id);
    }
    EXPECT_EQ(ids.size(), methods.size()) << "method ids must be unique";
}

TEST(InjectionMethodRegistry, IdsRoundTrip) {
    for (const auto& descriptor : allMethods()) {
        const auto parsed = methodFromId(descriptor.id);
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(*parsed, descriptor.method);
        EXPECT_EQ(describe(*parsed).id, descriptor.id);
    }
}

TEST(InjectionMethodRegistry, UnknownIdReturnsNullopt) {
    EXPECT_FALSE(methodFromId("does-not-exist").has_value());
    EXPECT_FALSE(methodFromId("").has_value());
}

TEST(InjectionMethodRegistry, FlagsAreCorrect) {
    EXPECT_TRUE(describe(InjectionMethod::ManualMap).manualMapping);
    EXPECT_TRUE(describe(InjectionMethod::ReflectiveLoader).manualMapping);
    EXPECT_FALSE(describe(InjectionMethod::CreateRemoteThread).manualMapping);
    EXPECT_TRUE(describe(InjectionMethod::SetWindowsHook).needsGuiThread);
    EXPECT_FALSE(describe(InjectionMethod::ManualMap).needsGuiThread);
}

TEST(InjectionMethodRegistry, FactoryBuildsEveryMethod) {
    for (const auto& descriptor : allMethods()) {
        auto injector = makeInjector(descriptor.method);
        ASSERT_NE(injector, nullptr);
        EXPECT_EQ(injector->method(), descriptor.method);
    }
}
