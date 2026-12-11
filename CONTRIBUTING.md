# Contributing to Lotus Injector

Thanks for your interest in improving Lotus. This document covers the workflow,
coding standards, and the scope boundaries the project keeps.

## Development setup

```powershell
# Prerequisites: Visual Studio 2022 (Desktop C++), CMake 3.21+, Ninja, vcpkg.
git clone https://github.com/june-s13/Lotus-Injector.git
cd Lotus-Injector
$env:VCPKG_ROOT = "C:\path\to\vcpkg"
cmake --preset x64
cmake --build --preset x64-release
ctest --preset x64-release
```

## Coding standards

- **C++20**, warnings-as-friction: builds are `/W4 /permissive-`.
- Format with the bundled `.clang-format` (CI enforces it).
- Static analysis via the bundled `.clang-tidy` is encouraged locally.
- Prefer RAII over manual cleanup. Every raw Win32 handle lives in a
  `lotus::WinHandle`; every remote allocation lives in a `RemoteMemory` guard.
- Core logic must not depend on the GUI. The dependency direction is
  `gui`/`cli` → `core`, never the reverse.

## Adding a new injection method

1. Add a value to `InjectionMethod` and describe it in `kMethodTable`
   (`InjectionMethod.cpp`).
2. Implement `IInjector` in `src/core/src/methods/`.
3. Register it in the factory (`makeInjector`).
4. Add a unit test for any pure logic you can isolate.
5. Document it in `docs/injection-methods.md`.

The GUI and CLI pick up new methods automatically from the registry — no UI
changes required.

## Scope boundaries

See `SECURITY.md`. Lotus is a loader for authorized testing. Contributions that
turn it into an offensive framework (payloads, hollowing, product-specific
bypasses, persistence, network features) will be declined. Everything here
should be something you'd be comfortable demonstrating in a job interview.

## Commit messages

Conventional Commits, e.g. `feat(core): add QueueUserAPC injector`,
`fix(gui): keep process list sorted by PID`, `docs: expand manual-map notes`.
