#pragma once

#include <cstdint>
#include <string_view>

namespace lotus {

/// Compile-time version/identity information for the whole project.
struct Version {
    static constexpr std::uint32_t kMajor = 2;
    static constexpr std::uint32_t kMinor = 0;
    static constexpr std::uint32_t kPatch = 0;

    static constexpr std::string_view kString = "2.0.0";

    /// Product name. LotusHat is the toolkit; the injector is one module of it.
    static constexpr std::string_view kProduct = "LotusHat";
    static constexpr std::string_view kCodename = "Still Water";
    static constexpr std::string_view kTagline =
        "A tranquil toolkit for authorized offensive security";
};

} // namespace lotus
