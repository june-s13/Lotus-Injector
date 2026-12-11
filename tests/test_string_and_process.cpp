#include "lotus/core/Process.hpp"
#include "lotus/core/StringUtils.hpp"

#include <gtest/gtest.h>

#include <windows.h>

using namespace lotus;

TEST(StringUtils, CaseInsensitiveEquals) {
    EXPECT_TRUE(str::iequals("Notepad.EXE", "notepad.exe"));
    EXPECT_FALSE(str::iequals("abc", "abcd"));
    EXPECT_FALSE(str::iequals("abc", "abd"));
}

TEST(StringUtils, CaseInsensitiveContains) {
    EXPECT_TRUE(str::icontains("chrome.exe", "CHROME"));
    EXPECT_TRUE(str::icontains("anything", "")); // empty needle always matches
    EXPECT_FALSE(str::icontains("a", "abc"));    // needle longer than haystack
}

TEST(StringUtils, WidenNarrowRoundTrip) {
    const std::string original = "C:\\Program Files\\lotus_demo.dll";
    EXPECT_EQ(str::narrow(str::widen(original)), original);
}

TEST(StringUtils, FormatSystemErrorIncludesHexCode) {
    const std::string message = str::formatSystemError(ERROR_ACCESS_DENIED);
    EXPECT_NE(message.find("0x"), std::string::npos);
}

TEST(Process, EnumerateIncludesCurrentProcess) {
    const auto self = static_cast<std::uint32_t>(::GetCurrentProcessId());
    const auto all = process::enumerate();
    ASSERT_FALSE(all.empty());

    bool found = false;
    for (const auto& p : all) {
        if (p.pid == self) {
            found = true;
            break;
        }
    }
    EXPECT_TRUE(found);

    const auto byPid = process::byPid(self);
    ASSERT_TRUE(byPid.has_value());
    EXPECT_EQ(byPid->pid, self);
}

TEST(Process, SelfArchitectureMatchesBuild) {
#ifdef _WIN64
    EXPECT_EQ(currentProcessArchitecture(), Architecture::X64);
#else
    EXPECT_EQ(currentProcessArchitecture(), Architecture::X86);
#endif
}
