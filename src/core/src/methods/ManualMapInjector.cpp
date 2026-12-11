#include "lotus/core/Logger.hpp"
#include "lotus/core/pe/PeImage.hpp"
#include "lotus/core/StringUtils.hpp"

#include <cstring>
#include <vector>

#include "methods/InjectorCommon.hpp"
#include "methods/Methods.hpp"

namespace lotus::methods {
namespace {

// Function pointers the in-target loader stub needs. They're resolved in *our*
// process but, being kernel32 exports, are valid in the target too.
using LoadLibraryAFn = HINSTANCE(WINAPI*)(const char*);
using GetProcAddressFn = FARPROC(WINAPI*)(HMODULE, const char*);

/// Parameter block handed to the loader stub. Laid out identically on both
/// sides because it's the same compiled struct.
struct LoaderData {
    BYTE* imageBase;             ///< Base of the mapped image in the target.
    LoadLibraryAFn loadLibraryA; ///< For resolving import module names.
    GetProcAddressFn getProcAddress;
    BOOL callEntryPoint;
};

// ---------------------------------------------------------------------------
// The loader stub. This runs *inside the target*. It is copied there byte for
// byte, so it must be position-independent: no CRT, no string literals, no
// globals — every external call goes through the LoaderData pointers, and every
// address is relative to the image it is fixing up.
// ---------------------------------------------------------------------------
#ifdef _MSC_VER
#pragma runtime_checks("", off)
#pragma optimize("", off)
#endif
__declspec(safebuffers) static void __stdcall loaderStub(LoaderData* data) {
    if (!data || !data->imageBase) {
        return;
    }

    BYTE* base = data->imageBase;
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto& optional = nt->OptionalHeader;

    // --- 1. Base relocations -------------------------------------------------
    BYTE* delta = base - optional.ImageBase;
    if (delta != nullptr && optional.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].Size) {
        auto* reloc = reinterpret_cast<IMAGE_BASE_RELOCATION*>(
            base + optional.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC].VirtualAddress);
        while (reloc->VirtualAddress) {
            const UINT count = (reloc->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
            auto* entries = reinterpret_cast<WORD*>(reloc + 1);
            for (UINT i = 0; i < count; ++i) {
                const WORD type = entries[i] >> 12;
                if (type == IMAGE_REL_BASED_DIR64 || type == IMAGE_REL_BASED_HIGHLOW) {
                    auto* patch = reinterpret_cast<ULONG_PTR*>(base + reloc->VirtualAddress +
                                                               (entries[i] & 0xFFF));
                    *patch += reinterpret_cast<ULONG_PTR>(delta);
                }
            }
            reloc = reinterpret_cast<IMAGE_BASE_RELOCATION*>(reinterpret_cast<BYTE*>(reloc) +
                                                             reloc->SizeOfBlock);
        }
    }

    // --- 2. Imports ----------------------------------------------------------
    if (optional.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].Size) {
        auto* import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(
            base + optional.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT].VirtualAddress);
        for (; import->Name; ++import) {
            char* moduleName = reinterpret_cast<char*>(base + import->Name);
            HINSTANCE module = data->loadLibraryA(moduleName);
            if (!module) {
                continue;
            }
            const DWORD originalThunk =
                import->OriginalFirstThunk ? import->OriginalFirstThunk : import->FirstThunk;
            auto* nameRef = reinterpret_cast<ULONG_PTR*>(base + originalThunk);
            auto* funcRef = reinterpret_cast<ULONG_PTR*>(base + import->FirstThunk);
            for (; *nameRef; ++nameRef, ++funcRef) {
                if (IMAGE_SNAP_BY_ORDINAL(*nameRef)) {
                    *funcRef = reinterpret_cast<ULONG_PTR>(data->getProcAddress(
                        module, reinterpret_cast<char*>(IMAGE_ORDINAL(*nameRef))));
                } else {
                    auto* byName = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + (*nameRef));
                    *funcRef =
                        reinterpret_cast<ULONG_PTR>(data->getProcAddress(module, byName->Name));
                }
            }
        }
    }

    // --- 3. TLS callbacks ----------------------------------------------------
    if (optional.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS].Size) {
        auto* tls = reinterpret_cast<IMAGE_TLS_DIRECTORY*>(
            base + optional.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS].VirtualAddress);
        auto* callback = reinterpret_cast<PIMAGE_TLS_CALLBACK*>(tls->AddressOfCallBacks);
        for (; callback && *callback; ++callback) {
            (*callback)(base, DLL_PROCESS_ATTACH, nullptr);
        }
    }

    // --- 4. Entry point ------------------------------------------------------
    if (data->callEntryPoint && optional.AddressOfEntryPoint) {
        auto dllMain = reinterpret_cast<BOOL(WINAPI*)(HINSTANCE, DWORD, LPVOID)>(
            base + optional.AddressOfEntryPoint);
        dllMain(reinterpret_cast<HINSTANCE>(base), DLL_PROCESS_ATTACH, nullptr);
    }
}

#ifdef _MSC_VER
#pragma optimize("", on)
#pragma runtime_checks("", restore)
#endif

// We copy a fixed, generous block starting at loaderStub rather than measuring
// its exact length with a trailing marker function. Measuring by (end - start)
// is fragile: COMDAT folding (/OPT:ICF) and function-level linking can reorder
// or merge the marker, yielding a wrong size. The stub is small and ends in a
// `ret`, so copying extra trailing bytes is harmless — they are never executed.
// Reading this many bytes from our own .text is always safe (page-resident).
constexpr SIZE_T kStubCopySize = 0x1000;

/// Shape the raw PE into its in-memory layout (headers + sections at their
/// RVAs). Relocations/imports are fixed up later by the stub in the target.
std::vector<std::uint8_t> buildMappedImage(const pe::PeImage& image) {
    std::vector<std::uint8_t> mapped(image.sizeOfImage(), 0);
    std::memcpy(mapped.data(), image.data(), image.sizeOfHeaders());
    for (const auto& section : image.sections()) {
        if (section.SizeOfRawData == 0) {
            continue;
        }
        std::memcpy(mapped.data() + section.VirtualAddress,
                    image.data() + section.PointerToRawData,
                    section.SizeOfRawData);
    }
    return mapped;
}

class ManualMapInjector final : public IInjector {
public:
    InjectionMethod method() const override { return InjectionMethod::ManualMap; }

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
#ifdef _WIN64
        if (!image->is64Bit()) {
            return InjectionResult::fail("DLL is 32-bit but this is the x64 Lotus build");
        }
#else
        if (image->is64Bit()) {
            return InjectionResult::fail("DLL is 64-bit but this is the x86 Lotus build");
        }
#endif

        auto target = acquireTarget(request, kStandardAccess, error);
        if (!target) {
            return InjectionResult::fail(error);
        }

        // Reserve the image. Prefer the DLL's preferred base; fall back anywhere
        // (the stub relocates either way).
        RemoteMemory imageMemory(target->get(),
                                 image->sizeOfImage(),
                                 PAGE_EXECUTE_READWRITE,
                                 MEM_COMMIT | MEM_RESERVE,
                                 reinterpret_cast<LPVOID>(image->preferredBase()));
        if (!imageMemory.valid()) {
            imageMemory = RemoteMemory(target->get(), image->sizeOfImage(), PAGE_EXECUTE_READWRITE);
        }
        if (!imageMemory.valid()) {
            return InjectionResult::fail("VirtualAllocEx for the image failed: " +
                                         str::formatSystemError(::GetLastError()));
        }

        const auto mapped = buildMappedImage(*image);
        if (!imageMemory.write(mapped.data(), mapped.size())) {
            return InjectionResult::fail("Writing the mapped image failed");
        }

        // Build the loader-data block followed by the stub.
        LoaderData loaderData{};
        loaderData.imageBase = static_cast<BYTE*>(imageMemory.address());
        loaderData.loadLibraryA =
            reinterpret_cast<LoadLibraryAFn>(systemProcAddress(L"kernel32.dll", "LoadLibraryA"));
        loaderData.getProcAddress = reinterpret_cast<GetProcAddressFn>(
            systemProcAddress(L"kernel32.dll", "GetProcAddress"));
        loaderData.callEntryPoint = request.options.callEntryPoint ? TRUE : FALSE;
        if (!loaderData.loadLibraryA || !loaderData.getProcAddress) {
            return InjectionResult::fail("Could not resolve LoadLibraryA/GetProcAddress");
        }

        const SIZE_T dataSize = sizeof(LoaderData);
        const SIZE_T stubOffset = (dataSize + 0xF) & ~static_cast<SIZE_T>(0xF); // 16-byte align
        RemoteMemory loaderMemory(
            target->get(), stubOffset + kStubCopySize, PAGE_EXECUTE_READWRITE);
        if (!loaderMemory.valid() || !loaderMemory.write(&loaderData, dataSize) ||
            !loaderMemory.write(reinterpret_cast<void*>(&loaderStub), kStubCopySize, stubOffset)) {
            return InjectionResult::fail("Allocating/writing the loader stub failed");
        }

        auto stubEntry = reinterpret_cast<LPTHREAD_START_ROUTINE>(
            static_cast<BYTE*>(loaderMemory.address()) + stubOffset);
        const auto outcome = runRemoteThread(
            target->get(), stubEntry, loaderMemory.address(), request.options.timeoutMs);
        if (!outcome.completed) {
            return InjectionResult::fail(outcome.error);
        }

        // The image must persist; the loader scratch block can be freed.
        const std::uintptr_t base = imageMemory.addressValue();
        imageMemory.detach();

        if (request.options.eraseHeaders) {
            std::vector<std::uint8_t> zeros(image->sizeOfHeaders(), 0);
            ::WriteProcessMemory(
                target->get(), reinterpret_cast<LPVOID>(base), zeros.data(), zeros.size(), nullptr);
            LOTUS_DEBUG("Erased {} bytes of PE headers at 0x{:X}", zeros.size(), base);
        }

        return InjectionResult::ok("DLL manually mapped (no loader module entry)", base);
    }
};

} // namespace

std::unique_ptr<IInjector> makeManualMap() {
    return std::make_unique<ManualMapInjector>();
}

} // namespace lotus::methods
