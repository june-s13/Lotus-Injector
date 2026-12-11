# Changelog

All notable changes to this project are documented here. The format is based on
[Keep a Changelog](https://keepachangelog.com/en/1.1.0/), and the project
follows [Semantic Versioning](https://semver.org/).

## [Unreleased] — LotusHat

Rebrands the project from "Lotus Injector" to **LotusHat** and grows the injector
into one module of a broader toolkit.

### Added
- **Native C ABI** (`LotusHatCore.dll`, `src/capi`) wrapping the engine — the
  boundary the new UI consumes.
- **C# / WPF shell** (`src/shell`, `LotusHat.exe`) with a navigation rail and
  five modules: Injector, Process Explorer, PE Inspector, Detection Lab,
  Playbooks. Zero NuGet dependencies.
- **Process Explorer**: process + module browsing and module ejection
  (`ejectModule`, remote `FreeLibrary`).
- **PE Inspector**: import/export enumeration added to the PE parser; hashes and
  entropy computed in the shell.
- **Detection Lab**: per-method Win32/NT call sequence and defender observables,
  with a live run.
- **Playbooks**: JSON scenarios + HTML engagement-report export.
- **Inno Setup installer** (`installer/lotushat.iss`) and a release workflow that
  builds the native engine + shell and attaches `LotusHat-Setup.exe` to Releases.

### Changed
- CI now builds the native engine (x64/x86), the tests, and the C# shell.
- The Dear ImGui GUI is retired to an optional reference UI
  (`-DLOTUS_BUILD_IMGUI_GUI=ON`); the shipping GUI is the C# shell.

## [2.0.0] — 2026-12-10

Complete ground-up rewrite of the original 2024 college project. Nothing from
the 1.x codebase survives except the name, the lotus, and the Dracula palette.

### Added
- Pluggable injection engine behind an `IInjector` interface with a method
  registry — front-ends discover methods at runtime.
- Seven injection methods: CreateRemoteThread, NtCreateThreadEx, QueueUserAPC
  (incl. early-bird), SetWindowsHookEx, Thread Hijacking, Manual Mapping, and
  Reflective DLL Injection.
- A full user-mode PE loader powering manual mapping (section mapping, base
  relocations, import resolution, TLS callbacks, exception-table registration).
- Dear ImGui + Direct3D 11 GUI with dockable panels, live process picker, saved
  DLL profiles, a theme editor, and a non-blocking injection worker.
- Command-line front-end (`lotus-cli`) sharing the same core, for scripting and
  CI-driven detection tests.
- JSON-backed configuration, named profiles, and an audit log (spdlog).
- First-run authorization acknowledgement and per-injection audit trail.
- GoogleTest suite, GitHub Actions CI (x64/x86), clang-format/clang-tidy.

### Changed
- Build system moved from a hand-written GTKmm CMake script to a modular
  CMake 3.21 + vcpkg manifest with presets.
- GUI toolkit migrated from GTKmm 4 to Dear ImGui (native Win32/D3D11).

### Removed
- The hard-coded placeholder PID (`1234`) that made 1.x unable to actually
  select a target.

## [1.0.0] — 2024

- Initial release. Single method (CreateRemoteThread + LoadLibraryA), GTKmm 4
  UI, Dracula theme. "The World's Most Tranquil Injector."
