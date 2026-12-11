/*
 * LotusHat native C ABI — LotusHatCore.dll
 * ----------------------------------------
 * A flat, C-compatible surface over the C++ engine (lotus::core) so a managed
 * front-end (the C# WPF shell) can drive it through P/Invoke. The whole
 * injection / inspection engine stays native; this header is only the boundary.
 *
 * Conventions:
 *   - All strings are UTF-8.
 *   - Collections are returned as opaque snapshot handles; read them by index,
 *     then free the handle. This keeps object lifetimes on the native side and
 *     avoids handing C++ container memory across the ABI.
 *   - Text is copied into caller-provided buffers (pass NULL/0 to query only).
 *   - Calling convention is cdecl.
 */
#ifndef LOTUSHAT_H
#define LOTUSHAT_H

#include <stdint.h>

#if defined(_WIN32)
#if defined(LOTUSHAT_CAPI_BUILD)
#define LOTUSHAT_API __declspec(dllexport)
#else
#define LOTUSHAT_API __declspec(dllimport)
#endif
#else
#define LOTUSHAT_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* Architecture codes shared across the ABI. */
enum { LOTUSHAT_ARCH_UNKNOWN = 0, LOTUSHAT_ARCH_X86 = 1, LOTUSHAT_ARCH_X64 = 2 };

/* ---- Identity ---------------------------------------------------------- */
LOTUSHAT_API const char* LotusHat_Version(void);     /* e.g. "2.0.0" */
LOTUSHAT_API const char* LotusHat_ProductName(void); /* "LotusHat" */
LOTUSHAT_API int LotusHat_IsX64Build(void);          /* 1 if this DLL is 64-bit */

/* ---- Injection methods ------------------------------------------------- */
LOTUSHAT_API int LotusHat_MethodCount(void);
/* Fill UTF-8 id/name/summary + flags for method `index`. Returns 1 on success. */
LOTUSHAT_API int LotusHat_MethodInfo(int index,
                                     char* id,
                                     int idCap,
                                     char* name,
                                     int nameCap,
                                     char* summary,
                                     int summaryCap,
                                     int* manualMapping,
                                     int* needsGuiThread);

/* ---- Process snapshot -------------------------------------------------- */
typedef struct LotusHatProcessSnapshot LotusHatProcessSnapshot;
LOTUSHAT_API LotusHatProcessSnapshot* LotusHat_ProcessesCreate(void);
LOTUSHAT_API int LotusHat_ProcessesCount(LotusHatProcessSnapshot* snapshot);
/* Returns 1 on success, filling the out params for process `index`. */
LOTUSHAT_API int LotusHat_ProcessesGet(LotusHatProcessSnapshot* snapshot,
                                       int index,
                                       uint32_t* pid,
                                       char* name,
                                       int nameCap,
                                       char* path,
                                       int pathCap,
                                       int* arch,
                                       int* accessible);
LOTUSHAT_API void LotusHat_ProcessesFree(LotusHatProcessSnapshot* snapshot);

/* ---- Module snapshot (for a given process) ----------------------------- */
typedef struct LotusHatModuleSnapshot LotusHatModuleSnapshot;
LOTUSHAT_API LotusHatModuleSnapshot* LotusHat_ModulesCreate(uint32_t pid);
LOTUSHAT_API int LotusHat_ModulesCount(LotusHatModuleSnapshot* snapshot);
LOTUSHAT_API int LotusHat_ModulesGet(LotusHatModuleSnapshot* snapshot,
                                     int index,
                                     char* name,
                                     int nameCap,
                                     char* path,
                                     int pathCap,
                                     uint64_t* base,
                                     uint32_t* size);
LOTUSHAT_API void LotusHat_ModulesFree(LotusHatModuleSnapshot* snapshot);

/* Unload a module from a process by its base address (remote FreeLibrary).
 * Returns 1 on success; on failure returns 0 and fills `err` (UTF-8). */
LOTUSHAT_API int LotusHat_EjectModule(uint32_t pid, uint64_t moduleBase, char* err, int errCap);

/* ---- Injection --------------------------------------------------------- */
typedef struct {
    uint32_t pid;
    const char* dllPathUtf8;
    const char* methodId; /* stable id, e.g. "manual-map" */
    uint32_t timeoutMs;
    int callEntryPoint; /* 0/1 */
    int eraseHeaders;   /* 0/1 */
} LotusHatInjectRequest;

typedef struct {
    int success; /* 0/1 */
    uint64_t remoteBase;
    uint64_t elapsedMs;
    char message[512]; /* UTF-8, null-terminated */
} LotusHatInjectResult;

LOTUSHAT_API void LotusHat_Inject(const LotusHatInjectRequest* request,
                                  LotusHatInjectResult* result);

/* ---- PE inspection (for the PE Inspector module) ----------------------- */
typedef struct LotusHatPeInfo LotusHatPeInfo;
/* Parse a PE on disk. Returns NULL on failure and fills `err` (UTF-8). */
LOTUSHAT_API LotusHatPeInfo* LotusHat_PeInspect(const char* pathUtf8, char* err, int errCap);
LOTUSHAT_API int LotusHat_PeIs64(LotusHatPeInfo* pe);
LOTUSHAT_API int LotusHat_PeIsDll(LotusHatPeInfo* pe);
LOTUSHAT_API uint32_t LotusHat_PeSizeOfImage(LotusHatPeInfo* pe);
LOTUSHAT_API uint64_t LotusHat_PePreferredBase(LotusHatPeInfo* pe);
LOTUSHAT_API uint32_t LotusHat_PeEntryPointRva(LotusHatPeInfo* pe);
LOTUSHAT_API int LotusHat_PeSectionCount(LotusHatPeInfo* pe);
LOTUSHAT_API int LotusHat_PeSectionGet(LotusHatPeInfo* pe,
                                       int index,
                                       char* name,
                                       int nameCap,
                                       uint32_t* virtualAddress,
                                       uint32_t* virtualSize,
                                       uint32_t* rawSize,
                                       uint32_t* characteristics);

/* Import table, flattened to (module, function) pairs. */
LOTUSHAT_API int LotusHat_PeImportCount(LotusHatPeInfo* pe);
LOTUSHAT_API int LotusHat_PeImportGet(
    LotusHatPeInfo* pe, int index, char* module, int moduleCap, char* function, int functionCap);

/* Named exports. */
LOTUSHAT_API int LotusHat_PeExportCount(LotusHatPeInfo* pe);
LOTUSHAT_API int LotusHat_PeExportGet(LotusHatPeInfo* pe, int index, char* name, int nameCap);

LOTUSHAT_API void LotusHat_PeFree(LotusHatPeInfo* pe);

#ifdef __cplusplus
} /* extern "C" */
#endif

#endif /* LOTUSHAT_H */
