#include "lotus/core/InjectionMethod.hpp"

#include "lotus/core/Injector.hpp"
#include "lotus/core/StringUtils.hpp"

#include <array>

#include "methods/Methods.hpp"

namespace lotus {
namespace {

// Single source of truth for method metadata. Front-ends iterate this table,
// so adding a row (plus the implementation + factory case) is all it takes to
// surface a new technique everywhere.
constexpr std::array<MethodDescriptor, 7> kMethods{{
    {InjectionMethod::CreateRemoteThread,
     "create-remote-thread",
     "CreateRemoteThread",
     "Allocate the DLL path in the target and start LoadLibraryW on a new remote thread.",
     /*manualMapping=*/false,
     /*needsGuiThread=*/false},

    {InjectionMethod::NtCreateThreadEx,
     "nt-create-thread-ex",
     "NtCreateThreadEx",
     "Like CreateRemoteThread but via ntdll's NtCreateThreadEx, skipping some "
     "CreateRemoteThread-layer hooks.",
     false,
     false},

    {InjectionMethod::QueueUserApc,
     "queue-user-apc",
     "QueueUserAPC",
     "Queue a user-mode APC that calls LoadLibraryW; runs when a target thread "
     "next enters an alertable wait (incl. early-bird on a suspended process).",
     false,
     false},

    {InjectionMethod::SetWindowsHook,
     "set-windows-hook",
     "SetWindowsHookEx",
     "Install a WH_GETMESSAGE hook exported by the DLL; the OS maps it into GUI "
     "threads of the target.",
     false,
     true},

    {InjectionMethod::ThreadHijack,
     "thread-hijack",
     "Thread Hijacking",
     "Suspend an existing thread, point its instruction pointer at a LoadLibrary "
     "stub via SetThreadContext, then resume.",
     false,
     false},

    {InjectionMethod::ManualMap,
     "manual-map",
     "Manual Mapping",
     "Map the PE into the target ourselves — sections, relocations, imports, TLS "
     "— without LoadLibrary, leaving no loader module entry.",
     true,
     false},

    {InjectionMethod::ReflectiveLoader,
     "reflective",
     "Reflective DLL Injection",
     "Write the raw DLL into the target and call its exported ReflectiveLoader, "
     "which maps the image from within.",
     true,
     false},
}};

} // namespace

std::span<const MethodDescriptor> allMethods() {
    return {kMethods.data(), kMethods.size()};
}

const MethodDescriptor& describe(InjectionMethod method) {
    for (const auto& descriptor : kMethods) {
        if (descriptor.method == method) {
            return descriptor;
        }
    }
    return kMethods.front(); // unreachable for valid enum values
}

std::optional<InjectionMethod> methodFromId(std::string_view id) {
    for (const auto& descriptor : kMethods) {
        if (str::iequals(descriptor.id, id)) {
            return descriptor.method;
        }
    }
    return std::nullopt;
}

std::unique_ptr<IInjector> makeInjector(InjectionMethod method) {
    switch (method) {
        case InjectionMethod::CreateRemoteThread:
            return methods::makeCreateRemoteThread();
        case InjectionMethod::NtCreateThreadEx:
            return methods::makeNtCreateThreadEx();
        case InjectionMethod::QueueUserApc:
            return methods::makeQueueUserApc();
        case InjectionMethod::SetWindowsHook:
            return methods::makeSetWindowsHook();
        case InjectionMethod::ThreadHijack:
            return methods::makeThreadHijack();
        case InjectionMethod::ManualMap:
            return methods::makeManualMap();
        case InjectionMethod::ReflectiveLoader:
            return methods::makeReflective();
    }
    return nullptr;
}

} // namespace lotus
