// ---------------------------------------------------------------------------
// A compact reflective loader.
//
// When the Reflective injection method runs, Lotus writes this DLL's raw file
// into the target and starts a thread at this function's file offset. At that
// moment NOTHING is set up: no imports, no relocations, and — crucially — no
// access to our own global data or string literals, because those carry
// absolute addresses that have not been relocated.
//
// So this code is strictly position-independent:
//   * it locates kernel32 by walking the PEB loader list;
//   * it resolves LoadLibraryA / GetProcAddress / VirtualAlloc by parsing
//     kernel32's export table;
//   * it finds its own image base by scanning backwards for the MZ header;
//   * it maps a clean copy of the image (sections, relocations, imports, TLS)
//     and calls DllMain.
//
// Every string it needs is built on the stack from immediate characters, and it
// only ever calls its own (relatively-addressed) helpers until the real imports
// exist. Optimizations and /GS are disabled for this file (see CMakeLists) so
// the compiler can't insert CRT calls or absolute-addressed cookie checks.
// ---------------------------------------------------------------------------
#include <intrin.h>

#include <windows.h>

namespace {

// Partial LDR entry: only the fields we read, laid out to match ntdll.
struct LdrEntry {
    LIST_ENTRY InLoadOrderLinks;
    LIST_ENTRY InMemoryOrderLinks;
    LIST_ENTRY InInitOrderLinks;
    PVOID DllBase;
    PVOID EntryPoint;
    ULONG SizeOfImage;
    UNICODE_STRING FullDllName;
    UNICODE_STRING BaseDllName;
};

#ifdef _MSC_VER
#pragma optimize("", off)
#pragma runtime_checks("", off)
#endif

__declspec(safebuffers) WCHAR upperW(WCHAR c) {
    return (c >= L'a' && c <= L'z') ? static_cast<WCHAR>(c - 32) : c;
}

// Compare a counted wide string (module BaseDllName) to a null-terminated,
// already-uppercase stack string, case-insensitively.
__declspec(safebuffers) bool moduleNameMatches(const UNICODE_STRING& name, const WCHAR* upper) {
    if (!name.Buffer) {
        return false;
    }
    const USHORT count = name.Length / sizeof(WCHAR);
    USHORT i = 0;
    for (; i < count; ++i) {
        if (upper[i] == 0) {
            return false;
        }
        if (upperW(name.Buffer[i]) != upper[i]) {
            return false;
        }
    }
    return upper[i] == 0;
}

__declspec(safebuffers) int ansiCompare(const char* a, const char* b) {
    while (*a && *a == *b) {
        ++a;
        ++b;
    }
    return static_cast<int>(static_cast<unsigned char>(*a)) -
           static_cast<int>(static_cast<unsigned char>(*b));
}

// Walk the PEB InLoadOrderModuleList and return the base of a module by name.
__declspec(safebuffers) PVOID findModule(const WCHAR* upperName) {
#ifdef _WIN64
    const ULONG_PTR peb = __readgsqword(0x60);
    PVOID ldr = *reinterpret_cast<PVOID*>(peb + 0x18);
#else
    const ULONG_PTR peb = __readfsdword(0x30);
    PVOID ldr = *reinterpret_cast<PVOID*>(peb + 0x0C);
#endif
    auto* head = reinterpret_cast<LIST_ENTRY*>(reinterpret_cast<BYTE*>(ldr) + 0x10);
    for (LIST_ENTRY* cur = head->Flink; cur != head; cur = cur->Flink) {
        auto* entry = reinterpret_cast<LdrEntry*>(cur); // InLoadOrderLinks is first
        if (moduleNameMatches(entry->BaseDllName, upperName)) {
            return entry->DllBase;
        }
    }
    return nullptr;
}

// Resolve an export by name from an already-loaded module.
__declspec(safebuffers) FARPROC findExport(PVOID moduleBase, const char* name) {
    auto* base = reinterpret_cast<BYTE*>(moduleBase);
    auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(base);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    const auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT];
    if (!dir.VirtualAddress) {
        return nullptr;
    }
    auto* exp = reinterpret_cast<IMAGE_EXPORT_DIRECTORY*>(base + dir.VirtualAddress);
    auto* names = reinterpret_cast<DWORD*>(base + exp->AddressOfNames);
    auto* ordinals = reinterpret_cast<WORD*>(base + exp->AddressOfNameOrdinals);
    auto* functions = reinterpret_cast<DWORD*>(base + exp->AddressOfFunctions);
    for (DWORD i = 0; i < exp->NumberOfNames; ++i) {
        if (ansiCompare(reinterpret_cast<const char*>(base + names[i]), name) == 0) {
            return reinterpret_cast<FARPROC>(base + functions[ordinals[i]]);
        }
    }
    return nullptr;
}

// Returns an address inside the caller (i.e. inside the mapped image).
__declspec(noinline) ULONG_PTR hereAddress() {
    return reinterpret_cast<ULONG_PTR>(_ReturnAddress());
}

// Scan backwards from our own code for the MZ/PE header of the raw image.
__declspec(safebuffers) BYTE* findOwnBase() {
    ULONG_PTR p = hereAddress() & ~static_cast<ULONG_PTR>(0xFFF);
    for (;;) {
        auto* dos = reinterpret_cast<IMAGE_DOS_HEADER*>(p);
        if (dos->e_magic == IMAGE_DOS_SIGNATURE) {
            const LONG off = dos->e_lfanew;
            if (off > 0 && off < 0x1000) {
                auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(p + off);
                if (nt->Signature == IMAGE_NT_SIGNATURE) {
                    return reinterpret_cast<BYTE*>(p);
                }
            }
        }
        p -= 0x1000;
    }
}

using LoadLibraryAFn = HMODULE(WINAPI*)(LPCSTR);
using GetProcAddressFn = FARPROC(WINAPI*)(HMODULE, LPCSTR);
using VirtualAllocFn = LPVOID(WINAPI*)(LPVOID, SIZE_T, DWORD, DWORD);

__declspec(safebuffers) void copyBytes(BYTE* dst, const BYTE* src, SIZE_T n) {
    for (SIZE_T i = 0; i < n; ++i) {
        dst[i] = src[i];
    }
}

} // namespace

extern "C" __declspec(safebuffers) ULONG_PTR WINAPI ReflectiveLoader(LPVOID parameter) {
    // Stack-built names — never .rdata.
    WCHAR kernel32[] = {L'K', L'E', L'R', L'N', L'E', L'L', L'3', L'2', L'.', L'D', L'L', L'L', 0};
    char sLoadLibraryA[] = {'L', 'o', 'a', 'd', 'L', 'i', 'b', 'r', 'a', 'r', 'y', 'A', 0};
    char sGetProcAddress[] = {
        'G', 'e', 't', 'P', 'r', 'o', 'c', 'A', 'd', 'd', 'r', 'e', 's', 's', 0};
    char sVirtualAlloc[] = {'V', 'i', 'r', 't', 'u', 'a', 'l', 'A', 'l', 'l', 'o', 'c', 0};

    PVOID k32 = findModule(kernel32);
    if (!k32) {
        return 0;
    }
    auto loadLibraryA = reinterpret_cast<LoadLibraryAFn>(findExport(k32, sLoadLibraryA));
    auto getProcAddress = reinterpret_cast<GetProcAddressFn>(findExport(k32, sGetProcAddress));
    auto virtualAlloc = reinterpret_cast<VirtualAllocFn>(findExport(k32, sVirtualAlloc));
    if (!loadLibraryA || !getProcAddress || !virtualAlloc) {
        return 0;
    }

    BYTE* raw = findOwnBase();
    auto* rawNt = reinterpret_cast<IMAGE_NT_HEADERS*>(
        raw + reinterpret_cast<IMAGE_DOS_HEADER*>(raw)->e_lfanew);

    BYTE* image = static_cast<BYTE*>(virtualAlloc(nullptr,
                                                  rawNt->OptionalHeader.SizeOfImage,
                                                  MEM_COMMIT | MEM_RESERVE,
                                                  PAGE_EXECUTE_READWRITE));
    if (!image) {
        return 0;
    }

    // Headers + sections.
    copyBytes(image, raw, rawNt->OptionalHeader.SizeOfHeaders);
    IMAGE_SECTION_HEADER* section = IMAGE_FIRST_SECTION(rawNt);
    for (WORD i = 0; i < rawNt->FileHeader.NumberOfSections; ++i) {
        copyBytes(image + section[i].VirtualAddress,
                  raw + section[i].PointerToRawData,
                  section[i].SizeOfRawData);
    }

    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS*>(
        image + reinterpret_cast<IMAGE_DOS_HEADER*>(image)->e_lfanew);

    // Base relocations.
    const ULONG_PTR delta =
        reinterpret_cast<ULONG_PTR>(image) - static_cast<ULONG_PTR>(nt->OptionalHeader.ImageBase);
    const auto& relocDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_BASERELOC];
    if (delta && relocDir.Size) {
        auto* reloc = reinterpret_cast<IMAGE_BASE_RELOCATION*>(image + relocDir.VirtualAddress);
        while (reloc->VirtualAddress) {
            const DWORD count = (reloc->SizeOfBlock - sizeof(IMAGE_BASE_RELOCATION)) / sizeof(WORD);
            auto* list = reinterpret_cast<WORD*>(reloc + 1);
            for (DWORD i = 0; i < count; ++i) {
                const WORD type = list[i] >> 12;
                if (type == IMAGE_REL_BASED_DIR64 || type == IMAGE_REL_BASED_HIGHLOW) {
                    auto* patch = reinterpret_cast<ULONG_PTR*>(image + reloc->VirtualAddress +
                                                               (list[i] & 0xFFF));
                    *patch += delta;
                }
            }
            reloc = reinterpret_cast<IMAGE_BASE_RELOCATION*>(reinterpret_cast<BYTE*>(reloc) +
                                                             reloc->SizeOfBlock);
        }
    }

    // Imports.
    const auto& importDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (importDir.Size) {
        auto* import = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(image + importDir.VirtualAddress);
        for (; import->Name; ++import) {
            HMODULE module = loadLibraryA(reinterpret_cast<char*>(image + import->Name));
            if (!module) {
                continue;
            }
            const DWORD firstThunk =
                import->OriginalFirstThunk ? import->OriginalFirstThunk : import->FirstThunk;
            auto* nameRef = reinterpret_cast<ULONG_PTR*>(image + firstThunk);
            auto* funcRef = reinterpret_cast<ULONG_PTR*>(image + import->FirstThunk);
            for (; *nameRef; ++nameRef, ++funcRef) {
                if (IMAGE_SNAP_BY_ORDINAL(*nameRef)) {
                    *funcRef = reinterpret_cast<ULONG_PTR>(
                        getProcAddress(module, reinterpret_cast<LPCSTR>(IMAGE_ORDINAL(*nameRef))));
                } else {
                    auto* byName = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(image + *nameRef);
                    *funcRef = reinterpret_cast<ULONG_PTR>(getProcAddress(module, byName->Name));
                }
            }
        }
    }

    // TLS callbacks.
    const auto& tlsDir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_TLS];
    if (tlsDir.Size) {
        auto* tls = reinterpret_cast<IMAGE_TLS_DIRECTORY*>(image + tlsDir.VirtualAddress);
        auto* callback = reinterpret_cast<PIMAGE_TLS_CALLBACK*>(tls->AddressOfCallBacks);
        for (; callback && *callback; ++callback) {
            (*callback)(image, DLL_PROCESS_ATTACH, nullptr);
        }
    }

    // Entry point.
    if (nt->OptionalHeader.AddressOfEntryPoint) {
        auto dllMain = reinterpret_cast<BOOL(WINAPI*)(HINSTANCE, DWORD, LPVOID)>(
            image + nt->OptionalHeader.AddressOfEntryPoint);
        dllMain(reinterpret_cast<HINSTANCE>(image), DLL_PROCESS_ATTACH, parameter);
    }

    return reinterpret_cast<ULONG_PTR>(image);
}

#ifdef _MSC_VER
#pragma optimize("", on)
#pragma runtime_checks("", restore)
#endif
