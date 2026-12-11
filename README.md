<div align="center">

<img src="resources/lotus.png?v=2" alt="LotusHat" width="120" />

# LotusHat

**A tranquil toolkit for authorized offensive security**

A modular Windows red-team / blue-team toolkit built around a **native C++
engine** with a **modern C# (WPF) shell** — seven DLL-injection techniques, a
process/system explorer, a PE inspector, a detection lab, and a playbook runner.
It began as "Lotus Injector," a DLL injector I first built as a college project
in 2024, and grew into a full kit with the injector as just one module.

[![CI](https://github.com/june-s13/Lotus-Injector/actions/workflows/ci.yml/badge.svg)](https://github.com/june-s13/Lotus-Injector/actions/workflows/ci.yml)
[![Release](https://github.com/june-s13/Lotus-Injector/actions/workflows/release.yml/badge.svg)](https://github.com/june-s13/Lotus-Injector/releases)
[![C++20](https://img.shields.io/badge/engine-C%2B%2B20-00599C?logo=cplusplus)](https://en.cppreference.com/w/cpp/20)
[![.NET 8 WPF](https://img.shields.io/badge/shell-.NET%208%20WPF-512BD4?logo=dotnet)](https://dotnet.microsoft.com/)
[![Platform](https://img.shields.io/badge/platform-Windows%20x64%20%7C%20x86-0078D6?logo=windows)](#building)
[![License: MIT](https://img.shields.io/badge/License-MIT-ECA1C4.svg)](LICENSE)

</div>

> ⚠️ **Authorized use only.** LotusHat is a security-research tool. Use it solely
> on systems you own or have explicit written permission to test. It ships **no
> exploit, no payload, and no self-propagation** — it is a loader and inspection
> kit driven by privileges the operator already holds. See [SECURITY.md](SECURITY.md).

---

## What it is

Process injection is a dual-use technique — the same primitives power game
overlays, accessibility software, debuggers, and the EDR/anti-cheat engines that
*detect* injection. LotusHat implements the **documented** techniques cleanly so
red teams can validate detection coverage, blue teams can generate known-good
telemetry, and researchers can watch loaders behave in a lab.

```
┌─────────────────────────────────────────────────────────────┐
│  LotusHat.exe  —  C# / WPF shell (UI only)                    │
│     Injector · Process Explorer · PE Inspector ·              │
│     Detection Lab · Playbooks                                 │
└───────────────┬───────────────────────────────────────────────┘
                │  P/Invoke
┌───────────────▼───────────────────────────────────────────────┐
│  LotusHatCore.dll  —  native C ABI                             │
│     IInjector registry · PE loader · process/module queries    │
│     (the whole C++ engine, linked in statically)              │
└───────────────────────────────────────────────────────────────┘
```

The shell contains **no injection logic** — everything native lives behind one
flat C ABI (`src/capi/include/lotushat/lotushat.h`), so the engine is equally
usable from the shell, the CLI, or your own tooling.

## Modules

| Module | What it does |
| --- | --- |
| **Injector** | Pick a process, a DLL and a technique; inject on a background thread with a live log. Seven methods (below). |
| **Process Explorer** | Browse processes and the modules loaded in each; **eject** a module (remote `FreeLibrary`). |
| **PE Inspector** | Headers, section table with `R/W/X` flags, **imports & exports**, plus SHA‑256 / MD5 / size / Shannon entropy (packer hint). |
| **Detection Lab** | For each method, its exact Win32/NT **call sequence** and **what a defender sees** (Sysmon EIDs, ETW‑TI, kernel callbacks) — then run it live and watch the real outcome. |
| **Playbooks** | Define repeatable authorized-test scenarios in JSON, run them against resolved targets, and export a timestamped **HTML engagement report**. |

### Injection methods

| Method | Id | How it loads the DLL |
| --- | --- | --- |
| CreateRemoteThread | `create-remote-thread` | Remote thread at `LoadLibraryW`. The baseline. |
| NtCreateThreadEx | `nt-create-thread-ex` | Same, via the lower-level `ntdll` call. |
| QueueUserAPC | `queue-user-apc` | APC calling `LoadLibraryW`; fires on an alertable wait. |
| SetWindowsHookEx | `set-windows-hook` | OS maps a hook DLL into GUI threads. |
| Thread Hijacking | `thread-hijack` | Redirect a thread through a stub via `SetThreadContext`. |
| Manual Mapping | `manual-map` | Map the PE ourselves — no `LoadLibrary`, no module entry. |
| Reflective | `reflective` | Call the DLL's exported `ReflectiveLoader`. |

Full walkthrough with trade-offs and detection notes: [docs/injection-methods.md](docs/injection-methods.md).
Deliberately **out of scope** (and why that's a feature): process hollowing,
credential theft, C2, persistence, payload generation, EDR unhooking — see
[SECURITY.md](SECURITY.md).

---

## Install

**Grab the installer** from the [Releases](https://github.com/june-s13/Lotus-Injector/releases)
page — CI builds `LotusHat-Setup.exe` on every tagged version (unsigned, so
SmartScreen may warn on first run). Or build from source:

## Building

**Prerequisites:** 64-bit Windows, Visual Studio 2022 (Desktop C++), CMake ≥ 3.21,
Ninja, the [.NET 8 SDK](https://dotnet.microsoft.com/), and
[vcpkg](https://github.com/microsoft/vcpkg).

```powershell
git clone https://github.com/june-s13/Lotus-Injector.git
cd Lotus-Injector
$env:VCPKG_ROOT = "C:\vcpkg"

# 1) native engine -> build/x64/bin/Release/LotusHatCore.dll (+ CLI, demo DLL)
cmake --preset x64
cmake --build --preset x64-release
ctest --preset x64-release

# 2) the C# shell (auto-copies the native DLLs next to LotusHat.exe)
dotnet build src/shell/LotusHat.Shell/LotusHat.Shell.csproj -c Release

# 3) (optional) a single self-contained exe
dotnet publish src/shell/LotusHat.Shell/LotusHat.Shell.csproj -c Release `
    -r win-x64 --self-contained -p:PublishSingleFile=true
```

Run `LotusHat.exe` from the shell's `bin` output. For 32-bit targets, use the
`x86` preset and an x86 publish (injector and target must share architecture).

### Repository layout

```
src/core      native engine (lotus::core) — injection, PE parser, process queries
src/capi      LotusHatCore.dll — the flat C ABI the shell consumes
src/cli       lotus-cli.exe — scriptable front-end over the same engine
src/shell     LotusHat.Shell — the C# / WPF application
payloads      benign demo DLL (MessageBox + reflective loader) for testing
examples      sample playbooks
tests         GoogleTest suite for the engine
installer     Inno Setup script -> LotusHat-Setup.exe
```

## Usage

**GUI** — launch `LotusHat.exe`, accept the one-time authorized-use notice, pick
a module from the left rail. Try the Injector against a throwaway `notepad.exe`
with the bundled `lotus_demo.dll` — it pops a message box to confirm the load.

**CLI** — for automation and CI-driven detection tests:

```powershell
lotus-cli list notepad
lotus-cli methods
lotus-cli inject --process notepad.exe --dll lotus_demo.dll --method manual-map --yes
```

**Playbooks** — see `examples/playbooks/notepad-smoke.json` for the format.

---

## Design notes

- **One-way dependency.** `src/shell` and `src/cli` depend on the engine, never
  the reverse. Add an injection method by adding one row to the registry, one
  implementation, and one factory case — the UI and CLI pick it up automatically.
- **RAII everywhere Win32 leaks** — handles, remote allocations, suspended
  threads all release deterministically.
- **No managed dependencies in the shell** — just .NET 8 + WPF, so the build
  stays simple; the engine's only third-party libs (spdlog, nlohmann-json,
  CLI11, GoogleTest) come through vcpkg.
- **CI builds the whole stack** — native (x64/x86) + tests + the C# shell — and
  tagged releases produce the installer. clang-format and clang-tidy configs
  included.

More in [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) and [CHANGELOG.md](CHANGELOG.md).

## License & credits

MIT © 2024–2026 june-s13. See [LICENSE](LICENSE). Techniques are drawn from
public Windows-internals and malware-analysis literature. Built with
[spdlog](https://github.com/gabime/spdlog),
[nlohmann/json](https://github.com/nlohmann/json),
[CLI11](https://github.com/CLIUtils/CLI11), and
[GoogleTest](https://github.com/google/googletest). Use responsibly.
