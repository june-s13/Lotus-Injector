#include "lotus/core/Logger.hpp"
#include "lotus/core/pe/PeImage.hpp"
#include "lotus/core/StringUtils.hpp"

#include <vector>

#include "methods/InjectorCommon.hpp"
#include "methods/Methods.hpp"

namespace lotus::methods {
namespace {

// The export every reflective DLL must provide. Our demo DLL ships one; see
// payloads/demo_dll/ReflectiveLoader.cpp.
constexpr const char* kReflectiveExport = "ReflectiveLoader";

/// Reflective injection pushes the loader *into the DLL itself*. We write the
/// raw file into the target and start a thread at the DLL's ReflectiveLoader
/// export, which maps the image from within — so there is no LoadLibrary call
/// and the image is backed by private, not file-mapped, memory.
class ReflectiveInjector final : public IInjector {
public:
    InjectionMethod method() const override { return InjectionMethod::ReflectiveLoader; }

    InjectionResult inject(const InjectionRequest& request) override {
        std::string error;
        const auto bytes = readFile(request.dllPath, error);
        if (bytes.empty()) {
            return InjectionResult::fail(error);
        }

        auto image = pe::PeImage::parse(bytes, error);
        if (!image) {
            return InjectionResult::fail(error);
        }

        const auto loaderRva = image->exportRva(kReflectiveExport);
        if (!loaderRva) {
            return InjectionResult::fail(
                "DLL does not export 'ReflectiveLoader'. Reflective injection requires a DLL "
                "built with a reflective loader (see payloads/demo_dll). Use Manual Map for an "
                "ordinary DLL.");
        }
        // We write the raw file, so jump to the loader's *file* offset.
        const auto loaderOffset = image->rvaToOffset(*loaderRva);
        if (!loaderOffset) {
            return InjectionResult::fail("ReflectiveLoader RVA does not map to a file offset");
        }

        auto target = acquireTarget(request, kStandardAccess, error);
        if (!target) {
            return InjectionResult::fail(error);
        }

        RemoteMemory rawImage(target->get(), bytes.size(), PAGE_EXECUTE_READWRITE);
        if (!rawImage.valid() || !rawImage.write(bytes.data(), bytes.size())) {
            return InjectionResult::fail("Allocating/writing the raw DLL failed: " +
                                         str::formatSystemError(::GetLastError()));
        }

        auto loaderEntry = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            static_cast<BYTE*>(rawImage.address()) + *loaderOffset);

        const auto outcome =
            runRemoteThread(target->get(), loaderEntry, nullptr, request.options.timeoutMs);
        if (!outcome.completed) {
            return InjectionResult::fail(outcome.error);
        }

        // The loader maps a fresh copy of the image; the raw buffer can stay
        // (the loader may reference it) — keep it to be safe.
        const std::uintptr_t base = rawImage.addressValue();
        rawImage.detach();

        return InjectionResult::ok("Reflective loader executed in target", base);
    }
};

} // namespace

std::unique_ptr<IInjector> makeReflective() {
    return std::make_unique<ReflectiveInjector>();
}

} // namespace lotus::methods
