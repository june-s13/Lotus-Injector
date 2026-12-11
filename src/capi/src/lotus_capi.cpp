// Implementation of the LotusHat native C ABI. Thin, defensive adapters over
// lotus::core — no logic lives here beyond marshaling to/from the flat types.

#include "lotus/core/InjectionMethod.hpp"
#include "lotus/core/Injector.hpp"
#include "lotus/core/pe/PeImage.hpp"
#include "lotus/core/Process.hpp"
#include "lotus/core/StringUtils.hpp"
#include "lotus/core/Version.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <new>
#include <string>
#include <vector>

#include "lotushat/lotushat.h"

namespace {

// Copy a UTF-8 string into a caller buffer, truncating and always null-terminating.
void writeStr(std::string_view text, char* buffer, int capacity) {
    if (!buffer || capacity <= 0) {
        return;
    }
    const int n = static_cast<int>(
        std::min<std::size_t>(text.size(), static_cast<std::size_t>(capacity - 1)));
    std::memcpy(buffer, text.data(), static_cast<std::size_t>(n));
    buffer[n] = '\0';
}

int archCode(lotus::Architecture arch) {
    switch (arch) {
        case lotus::Architecture::X86:
            return LOTUSHAT_ARCH_X86;
        case lotus::Architecture::X64:
            return LOTUSHAT_ARCH_X64;
        default:
            return LOTUSHAT_ARCH_UNKNOWN;
    }
}

} // namespace

// Opaque handle definitions.
struct LotusHatProcessSnapshot {
    std::vector<lotus::ProcessInfo> items;
};
struct LotusHatModuleSnapshot {
    std::vector<lotus::ModuleInfo> items;
};
struct LotusHatPeInfo {
    lotus::pe::PeImage image;
    std::vector<lotus::pe::PeImage::ImportEntry> imports;
    std::vector<std::string> exports;
};

extern "C" {

// ---- Identity ----------------------------------------------------------
const char* LotusHat_Version(void) {
    return lotus::Version::kString.data();
}
const char* LotusHat_ProductName(void) {
    return lotus::Version::kProduct.data();
}
int LotusHat_IsX64Build(void) {
    return lotus::currentProcessArchitecture() == lotus::Architecture::X64 ? 1 : 0;
}

// ---- Methods -----------------------------------------------------------
int LotusHat_MethodCount(void) {
    return static_cast<int>(lotus::allMethods().size());
}

int LotusHat_MethodInfo(int index,
                        char* id,
                        int idCap,
                        char* name,
                        int nameCap,
                        char* summary,
                        int summaryCap,
                        int* manualMapping,
                        int* needsGuiThread) {
    const auto methods = lotus::allMethods();
    if (index < 0 || index >= static_cast<int>(methods.size())) {
        return 0;
    }
    const auto& m = methods[static_cast<std::size_t>(index)];
    writeStr(m.id, id, idCap);
    writeStr(m.name, name, nameCap);
    writeStr(m.summary, summary, summaryCap);
    if (manualMapping) {
        *manualMapping = m.manualMapping ? 1 : 0;
    }
    if (needsGuiThread) {
        *needsGuiThread = m.needsGuiThread ? 1 : 0;
    }
    return 1;
}

// ---- Processes ---------------------------------------------------------
LotusHatProcessSnapshot* LotusHat_ProcessesCreate(void) {
    auto* snapshot = new (std::nothrow) LotusHatProcessSnapshot();
    if (snapshot) {
        snapshot->items = lotus::process::enumerate();
    }
    return snapshot;
}

int LotusHat_ProcessesCount(LotusHatProcessSnapshot* snapshot) {
    return snapshot ? static_cast<int>(snapshot->items.size()) : 0;
}

int LotusHat_ProcessesGet(LotusHatProcessSnapshot* snapshot,
                          int index,
                          uint32_t* pid,
                          char* name,
                          int nameCap,
                          char* path,
                          int pathCap,
                          int* arch,
                          int* accessible) {
    if (!snapshot || index < 0 || index >= static_cast<int>(snapshot->items.size())) {
        return 0;
    }
    const auto& p = snapshot->items[static_cast<std::size_t>(index)];
    if (pid) {
        *pid = p.pid;
    }
    writeStr(p.name, name, nameCap);
    writeStr(p.imagePath, path, pathCap);
    if (arch) {
        *arch = archCode(p.arch);
    }
    if (accessible) {
        *accessible = p.accessible ? 1 : 0;
    }
    return 1;
}

void LotusHat_ProcessesFree(LotusHatProcessSnapshot* snapshot) {
    delete snapshot;
}

// ---- Modules -----------------------------------------------------------
LotusHatModuleSnapshot* LotusHat_ModulesCreate(uint32_t pid) {
    auto* snapshot = new (std::nothrow) LotusHatModuleSnapshot();
    if (snapshot) {
        snapshot->items = lotus::process::modules(pid);
    }
    return snapshot;
}

int LotusHat_ModulesCount(LotusHatModuleSnapshot* snapshot) {
    return snapshot ? static_cast<int>(snapshot->items.size()) : 0;
}

int LotusHat_ModulesGet(LotusHatModuleSnapshot* snapshot,
                        int index,
                        char* name,
                        int nameCap,
                        char* path,
                        int pathCap,
                        uint64_t* base,
                        uint32_t* size) {
    if (!snapshot || index < 0 || index >= static_cast<int>(snapshot->items.size())) {
        return 0;
    }
    const auto& m = snapshot->items[static_cast<std::size_t>(index)];
    writeStr(m.name, name, nameCap);
    writeStr(m.path, path, pathCap);
    if (base) {
        *base = m.baseAddress;
    }
    if (size) {
        *size = m.size;
    }
    return 1;
}

void LotusHat_ModulesFree(LotusHatModuleSnapshot* snapshot) {
    delete snapshot;
}

// ---- Injection ---------------------------------------------------------
void LotusHat_Inject(const LotusHatInjectRequest* request, LotusHatInjectResult* result) {
    if (!result) {
        return;
    }
    result->success = 0;
    result->remoteBase = 0;
    result->elapsedMs = 0;
    result->message[0] = '\0';
    if (!request) {
        writeStr("Null request", result->message, sizeof(result->message));
        return;
    }

    const auto method = lotus::methodFromId(request->methodId ? request->methodId : "");
    if (!method) {
        writeStr("Unknown injection method id", result->message, sizeof(result->message));
        return;
    }

    lotus::InjectionRequest req;
    req.pid = request->pid;
    req.dllPath = request->dllPathUtf8 ? request->dllPathUtf8 : "";
    req.method = *method;
    req.options.timeoutMs = request->timeoutMs ? request->timeoutMs : 10000;
    req.options.callEntryPoint = request->callEntryPoint != 0;
    req.options.eraseHeaders = request->eraseHeaders != 0;

    auto injector = lotus::makeInjector(*method);
    if (!injector) {
        writeStr("No injector implementation", result->message, sizeof(result->message));
        return;
    }

    const lotus::InjectionResult out = injector->inject(req);
    result->success = out.success ? 1 : 0;
    result->remoteBase = out.remoteModuleBase;
    result->elapsedMs = static_cast<uint64_t>(out.elapsed.count());
    writeStr(out.message, result->message, sizeof(result->message));
}

// ---- PE inspection -----------------------------------------------------
LotusHatPeInfo* LotusHat_PeInspect(const char* pathUtf8, char* err, int errCap) {
    if (!pathUtf8) {
        writeStr("Null path", err, errCap);
        return nullptr;
    }

    std::ifstream file(std::filesystem::path(lotus::str::widen(pathUtf8)), std::ios::binary);
    if (!file) {
        writeStr("Cannot open file", err, errCap);
        return nullptr;
    }
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(file)),
                                    std::istreambuf_iterator<char>());

    std::string error;
    auto image = lotus::pe::PeImage::parse(bytes, error);
    if (!image) {
        writeStr(error, err, errCap);
        return nullptr;
    }
    auto* info = new (std::nothrow) LotusHatPeInfo{std::move(*image), {}, {}};
    if (info) {
        info->imports = info->image.imports();
        info->exports = info->image.exports();
    }
    return info;
}

int LotusHat_PeIs64(LotusHatPeInfo* pe) {
    return pe && pe->image.is64Bit() ? 1 : 0;
}
int LotusHat_PeIsDll(LotusHatPeInfo* pe) {
    return pe && pe->image.isDll() ? 1 : 0;
}
uint32_t LotusHat_PeSizeOfImage(LotusHatPeInfo* pe) {
    return pe ? pe->image.sizeOfImage() : 0;
}
uint64_t LotusHat_PePreferredBase(LotusHatPeInfo* pe) {
    return pe ? static_cast<uint64_t>(pe->image.preferredBase()) : 0;
}
uint32_t LotusHat_PeEntryPointRva(LotusHatPeInfo* pe) {
    return pe ? pe->image.entryPointRva() : 0;
}
int LotusHat_PeSectionCount(LotusHatPeInfo* pe) {
    return pe ? static_cast<int>(pe->image.sections().size()) : 0;
}

int LotusHat_PeSectionGet(LotusHatPeInfo* pe,
                          int index,
                          char* name,
                          int nameCap,
                          uint32_t* virtualAddress,
                          uint32_t* virtualSize,
                          uint32_t* rawSize,
                          uint32_t* characteristics) {
    if (!pe) {
        return 0;
    }
    const auto sections = pe->image.sections();
    if (index < 0 || index >= static_cast<int>(sections.size())) {
        return 0;
    }
    const auto& s = sections[static_cast<std::size_t>(index)];

    char nameBuf[9];
    std::memcpy(nameBuf, s.Name, 8);
    nameBuf[8] = '\0';
    writeStr(nameBuf, name, nameCap);

    if (virtualAddress) {
        *virtualAddress = s.VirtualAddress;
    }
    if (virtualSize) {
        *virtualSize = s.Misc.VirtualSize;
    }
    if (rawSize) {
        *rawSize = s.SizeOfRawData;
    }
    if (characteristics) {
        *characteristics = s.Characteristics;
    }
    return 1;
}

int LotusHat_PeImportCount(LotusHatPeInfo* pe) {
    return pe ? static_cast<int>(pe->imports.size()) : 0;
}

int LotusHat_PeImportGet(
    LotusHatPeInfo* pe, int index, char* module, int moduleCap, char* function, int functionCap) {
    if (!pe || index < 0 || index >= static_cast<int>(pe->imports.size())) {
        return 0;
    }
    const auto& entry = pe->imports[static_cast<std::size_t>(index)];
    writeStr(entry.module, module, moduleCap);
    writeStr(entry.function, function, functionCap);
    return 1;
}

int LotusHat_PeExportCount(LotusHatPeInfo* pe) {
    return pe ? static_cast<int>(pe->exports.size()) : 0;
}

int LotusHat_PeExportGet(LotusHatPeInfo* pe, int index, char* name, int nameCap) {
    if (!pe || index < 0 || index >= static_cast<int>(pe->exports.size())) {
        return 0;
    }
    writeStr(pe->exports[static_cast<std::size_t>(index)], name, nameCap);
    return 1;
}

void LotusHat_PeFree(LotusHatPeInfo* pe) {
    delete pe;
}

// ---- Module ejection ---------------------------------------------------
int LotusHat_EjectModule(uint32_t pid, uint64_t moduleBase, char* err, int errCap) {
    std::string error;
    const bool ok = lotus::ejectModule(pid, static_cast<std::uintptr_t>(moduleBase), error);
    if (!ok) {
        writeStr(error, err, errCap);
    }
    return ok ? 1 : 0;
}

} // extern "C"
