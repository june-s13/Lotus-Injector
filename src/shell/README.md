# LotusHat shell (C# / WPF)

The graphical front-end. It contains **no injection logic** — it drives the
native engine (`LotusHatCore.dll`) entirely through P/Invoke
(`Interop/NativeEngine.cs`). No NuGet packages; just the .NET 8 SDK + WPF.

```
LotusHat.Shell/
├─ Interop/NativeEngine.cs     P/Invoke bindings to LotusHatCore.dll
├─ Models/EngineModels.cs      plain records the UI binds to
├─ Mvvm/                       tiny ObservableObject + (Async)RelayCommand
├─ ViewModels/                 MainViewModel (nav), InjectorViewModel, Placeholder
├─ Views/                      InjectorView, PlaceholderView
├─ Themes/Lotus.xaml           dark jade/lotus theme
├─ App.xaml / MainWindow.xaml  shell + navigation rail
└─ app.manifest                asInvoker, per-monitor DPI
```

## Build

You need the native engine built first (it produces `LotusHatCore.dll`):

```powershell
# 1) native engine (from the repo root)
$env:VCPKG_ROOT = "C:\vcpkg"
cmake --preset x64
cmake --build --preset x64-release        # -> build/x64/bin/Release/LotusHatCore.dll

# 2) the shell
cd src/shell
dotnet build -c Release
```

The shell's `.csproj` auto-copies `LotusHatCore.dll` (and `lotus_demo.dll`) from
`build/x64/bin/Release` next to `LotusHat.exe` after it builds. If your native
output is elsewhere, point it there:

```powershell
dotnet build -c Release -p:NativeBinDir=C:\path\to\native\bin
```

Run `LotusHat.exe` from `src/shell/LotusHat.Shell/bin/x64/Release/net8.0-windows/`.

## Single-file, self-contained publish (no .NET install needed to run)

```powershell
dotnet publish LotusHat.Shell -c Release -r win-x64 --self-contained `
    -p:PublishSingleFile=true -p:NativeBinDir=C:\path\to\native\bin
```

This yields one `LotusHat.exe`. `LotusHatCore.dll` and `lotus_demo.dll` sit beside
it (native DLLs aren't folded into the single file). The installer (Phase 4)
bundles all three.

## Architecture must match

`LotusHat.exe` is built x64 by default and loads the **x64** `LotusHatCore.dll`,
which injects into **x64** targets. For 32-bit targets, build everything x86.
