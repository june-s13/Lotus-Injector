#pragma once

#include "lotus/core/InjectionMethod.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>

namespace lotus {

/// Knobs that tune how an injection is performed. Not every option applies to
/// every method; injectors ignore options they don't support.
struct InjectionOptions {
    /// Manual map / reflective: overwrite the DLL's PE header after mapping so
    /// casual memory scans can't trivially recover it. (Research convenience,
    /// not a serious anti-analysis measure.)
    bool eraseHeaders = false;

    /// Manual map / reflective: call DllMain with DLL_PROCESS_ATTACH.
    bool callEntryPoint = true;

    /// How long to wait for a remote thread / APC to complete, in milliseconds.
    std::uint32_t timeoutMs = 10'000;

    /// Optional pause after a successful inject (useful when scripting).
    std::uint32_t postInjectDelayMs = 0;
};

/// A fully-specified request to inject one DLL into one process.
struct InjectionRequest {
    std::uint32_t pid = 0;
    std::string dllPath; ///< UTF-8 path to the DLL on disk.
    InjectionMethod method = InjectionMethod::CreateRemoteThread;
    InjectionOptions options;
};

/// Outcome of an injection attempt.
struct InjectionResult {
    bool success = false;
    std::uintptr_t remoteModuleBase = 0; ///< Base address in the target, when known.
    std::string message;                 ///< Human-readable summary or error.
    std::chrono::milliseconds elapsed{0};

    static InjectionResult ok(std::string message, std::uintptr_t base = 0) {
        return {true, base, std::move(message), {}};
    }
    static InjectionResult fail(std::string message) { return {false, 0, std::move(message), {}}; }
};

/// Interface implemented by every injection technique.
///
/// Implementations are stateless and cheap to construct; the engine builds one
/// per request via `makeInjector`. Keeping them behind this interface is what
/// lets the GUI/CLI treat every method uniformly and lets us add methods
/// without touching the front-ends.
class IInjector {
public:
    virtual ~IInjector() = default;

    [[nodiscard]] virtual InjectionMethod method() const = 0;

    /// Perform the injection. Never throws across the boundary — failures are
    /// reported through InjectionResult.
    [[nodiscard]] virtual InjectionResult inject(const InjectionRequest& request) = 0;
};

/// Factory: build the injector for a given method.
[[nodiscard]] std::unique_ptr<IInjector> makeInjector(InjectionMethod method);

} // namespace lotus
