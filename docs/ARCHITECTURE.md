# Architecture

LotusHat is a **native C++ engine** with thin front-ends on top. The guiding rule
is a **one-way dependency**: front-ends depend on the engine, never the reverse.
Everything injection- and inspection-related lives in `lotus::core` and is
exercised by the tests without any UI.

## Topology

```
  LotusHat.exe (C#/WPF shell)      lotus-cli.exe
     │  P/Invoke                       │  links
     ▼                                 │
  LotusHatCore.dll  ◄──────────────────┘
  (src/capi — a flat C ABI; lotus::core linked in statically)
     │
     ▼
  lotus::core  (engine: injection, PE loader, process/module queries)
```

- **`src/core`** — the engine. No UI, no ABI concerns. Pure C++20.
- **`src/capi`** → `LotusHatCore.dll` — a flat `extern "C"` surface
  (`lotushat/lotushat.h`) over the engine: identity, the method registry,
  process/module snapshots, inject, PE inspection (headers, sections, imports,
  exports), and module ejection. Strings cross as UTF-8; collections as opaque
  snapshot handles read by index. This one DLL is self-contained — the engine is
  linked in statically.
- **`src/shell`** → `LotusHat.exe` — the C# / WPF application. Contains **no**
  injection logic; it P/Invokes the ABI (`Interop/NativeEngine.cs`) and presents
  the five modules through an MVVM shell. Zero NuGet dependencies.
- **`src/cli`** → `lotus-cli.exe` — a scriptable front-end that links the engine
  directly (no ABI needed) for automation and CI-driven detection tests.

## The engine (`lotus::core`)

```
                 ┌─────────────────────────────────────────┐
                 │                lotus::core                │
                 │                                           │
  InjectionMethod│  ┌───────────┐   ┌────────────────────┐  │
  (registry) ───►│  │ IInjector │◄──┤ 7 method impls     │  │
                 │  └─────┬─────┘   │ (methods/*.cpp)    │  │
                 │        │         └─────────┬──────────┘  │
                 │        │                   │             │
                 │  ┌─────▼──────┐   ┌─────────▼─────────┐  │
                 │  │ Injection  │   │ pe::PeImage       │  │
                 │  │ Manager    │   │ Process / WinHandle│ │
                 │  │ (worker)   │   │ Config / Logger   │  │
                 │  └────────────┘   └───────────────────┘  │
                 └───────▲───────────────────▲──────────────┘
                         │                   │
                   ┌─────┴─────┐       ┌──────┴──────┐
                   │ capi DLL  │       │  lotus_cli  │
                   │ → C# shell│       │ (CLI11)     │
                   └───────────┘       └─────────────┘
```

(The InjectionManager background worker is used by the legacy ImGui reference UI
and remains available to any front-end; the C# shell runs injections on its own
background `Task` instead. The engine is identical either way.)

## Modules

| Component | Responsibility |
| --- | --- |
| `InjectionMethod` | The enum of techniques plus a static descriptor table (id, name, summary, flags). Single source of truth the front-ends iterate. |
| `IInjector` / `makeInjector` | The polymorphic boundary. One interface, one factory; each method is a self-contained `.cpp`. |
| `methods/InjectorCommon` | Shared primitives: `acquireTarget` (open + arch-validate), `RemoteMemory` (RAII `VirtualAllocEx`), `runRemoteThread`, system-proc resolution. |
| `pe::PeImage` | Read-only PE parser: headers, sections, data directories, RVA→offset, export lookup. Powers manual mapping and reflective offset discovery. |
| `Process` / `WinHandle` | Process/module enumeration, architecture detection (`IsWow64Process2` with a fallback), and a move-only handle guard. |
| `InjectionManager` | A single background worker with a job queue. The GUI submits and drains; it never blocks on an injection. |
| `Config` | JSON settings, named profiles, the first-run authorization flag. Corrupt input degrades to defaults. |
| `Logger` | spdlog with three sinks: console, a rotating file, and an in-memory ring buffer the GUI renders live. |

## The injection pipeline

1. A front-end builds an `InjectionRequest` (pid, DLL path, method, options).
2. `makeInjector(method)` returns the implementation.
3. The injector calls `acquireTarget` — open the process and reject an
   architecture mismatch early with a clear message.
4. The method does its specific work (write path / map image / install hook).
5. It returns an `InjectionResult` (success, optional remote base, message,
   elapsed). Nothing throws across the boundary.

In the GUI the steps after (1) run on the `InjectionManager` worker thread; the
window keeps rendering and shows results as they arrive.

## Design decisions worth calling out

- **Registry over switch-in-UI.** Methods are described once in `kMethods`. The
  combo box, the CLI `methods` command, and the docs all read the same table, so
  a new technique appears everywhere by adding one row and one factory case.
- **RAII everywhere Win32 leaks.** Handles (`WinHandle`), remote allocations
  (`RemoteMemory`), and suspended threads (a scope-guard) all release
  deterministically, including on every early-return error path.
- **Copied-code stubs are isolated and constrained.** Manual mapping copies a
  loader function into the target; the reflective loader runs from a raw buffer.
  Both are compiled with optimizations and `/GS` off and avoid the CRT, globals,
  and string literals so they stay position-independent. Incremental linking is
  disabled project-wide so taking a stub's address yields real code, not a thunk.
- **Architecture honesty.** Injector and target must share a bitness. Lotus
  validates this up front rather than failing cryptically deep in a remote call;
  ship both an x64 and an x86 build.

## Adding a method

1. Add an `InjectionMethod` enum value and a row in `kMethods`
   (`InjectionMethod.cpp`).
2. Implement `IInjector` in `src/core/src/methods/`, plus a `make…()` factory.
3. Add the factory to `makeInjector` and declare it in `methods/Methods.hpp`.
4. Unit-test any pure logic; document it in `injection-methods.md`.

No front-end changes are required.

## Threading model

- One UI thread (Win32 message pump + ImGui + D3D11 present on vsync).
- One injection worker (`InjectionManager`) processing jobs serially.
- Logging is thread-safe; the GUI reads a snapshot of the log buffer each frame.

The only shared state between UI and worker is the manager's guarded queue and
result vector, plus the log buffer — all mutex-protected.
