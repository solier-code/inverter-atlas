# Build Inverter Atlas for Windows

[Project](../README.md) · [macOS app](macos.md) · [Linux app](linux.md) · [Testing](testing.md)

The Windows app shows the same three pages as the [macOS app](macos.md) in a Win32 window hosting a [WebView2](https://developer.microsoft.com/microsoft-edge/webview2/) control. It bundles only the generated browser pages and contains no manufacturer firmware. Because `study.html` was written for the WKWebView message API, [`webview_host.cpp`](../src/windows/webview_host.cpp) injects a small shim that maps `window.webkit.messageHandlers` onto WebView2's channel, including a promise reply for the decision handler. Every decision comes from the shared C in [`src/app/study_cli.c`](../src/app/study_cli.c) and [`src/settings/settings.c`](../src/settings/settings.c), so results match the macOS and Linux apps.

**Scope.** The independent implementation is partial: 76 settings decisions for 8.32.121 and the E403 handler for 8.33.110. A byte-identical reassembly still contains vendor material, which is never bundled. The project makes no claim of a formally separated clean-room development process.

## Build

Use Visual Studio Build Tools (MSVC and the Windows 10/11 SDK) and Node.js 22+. The WebView2 control also needs the Evergreen WebView2 Runtime installed to run.

1. Open **Developer PowerShell for VS** in the repository root.
2. Obtain the SDK headers. With `nuget` on PATH the build script restores them automatically; otherwise install the `Microsoft.Web.WebView2` and `Microsoft.Windows.ImplementationLibrary` NuGet packages and pass their folders.
3. Build and self-test:

```powershell
node tools/build.cjs
pwsh tools/build-windows.ps1
```

This compiles the shared C core, `src/windows/app.cpp` and `src/windows/webview_host.cpp` into `dist/Inverter Atlas.win/InverterAtlas.exe`, copies the three HTML pages beside it, and runs the headless self-test.

## Check without the GUI

`make windows-check` cross-compiles the headless core with MinGW when it is available (and runs it under Wine if present), so the shared decision logic can be verified from Linux or CI. Where the Windows toolchain is absent it reports a clean skip; the full GUI must be built on Windows with the steps above.

## Run

Launch `dist\Inverter Atlas.win\InverterAtlas.exe`. Use the buttons to choose **Firmware package**, **Reconstructed C** or **3D room**. The firmware package mode loads only files whose SHA-256 matches [the manifest](../profiles/hesp.json); keep vendor files outside the repository.

## Headless decisions

```powershell
"dist\Inverter Atlas.win\InverterAtlas.exe" --decision 58371 0 9 10 6000 55 50 1 2
```

The nine decimal inputs and the JSON output match the [Linux app](linux.md#headless-decisions).
