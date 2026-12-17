# Build the Windows desktop app with MSVC and the WebView2 SDK.
#
# Run from a "Developer PowerShell for VS" (so cl.exe and the Windows SDK are
# on PATH) in the repository root:  pwsh tools/build-windows.ps1
#
# The WebView2 headers and import library come from the Microsoft.Web.WebView2
# NuGet package and WIL from Microsoft.Windows.ImplementationLibrary. Set
# -WebView2 and -Wil to their unpacked roots, or let the script restore them
# with nuget if nuget is on PATH. No manufacturer firmware is bundled.
param(
  [string]$WebView2 = "$PSScriptRoot\..\dist\win-build\packages\Microsoft.Web.WebView2",
  [string]$Wil      = "$PSScriptRoot\..\dist\win-build\packages\Microsoft.Windows.ImplementationLibrary"
)
$ErrorActionPreference = "Stop"
Set-Location "$PSScriptRoot\.."

# The browser pages must exist first (make build / node tools/build.cjs).
if (-not (Test-Path dist/index.html)) { node tools/build.cjs }

$bundle = "dist\Inverter Atlas.win"
$res = "$bundle\resources"
Remove-Item -Recurse -Force $bundle -ErrorAction SilentlyContinue
New-Item -ItemType Directory -Force -Path $res | Out-Null
# Keep vendor images out of the bundle: only the generated browser pages ship.
Copy-Item dist/index.html, dist/equipment-room.html, src/macos/study.html $res

if (Get-Command nuget -ErrorAction SilentlyContinue) {
  New-Item -ItemType Directory -Force -Path dist/win-build/packages | Out-Null
  nuget install Microsoft.Web.WebView2 -OutputDirectory dist/win-build/packages -ExcludeVersion
  nuget install Microsoft.Windows.ImplementationLibrary -OutputDirectory dist/win-build/packages -ExcludeVersion
}

$inc = "/I`"$WebView2\build\native\include`" /I`"$Wil\include`""
$loader = "`"$WebView2\build\native\x64\WebView2LoaderStatic.lib`""

# Console subsystem so --decision / --self-test print; the GUI still opens a window.
cl /nologo /std:c++17 /EHsc /W4 /DUNICODE /D_UNICODE /DATLAS_GUI $inc `
  src\windows\app.cpp src\windows\webview_host.cpp `
  /Tc src\app\study_cli.c /Tc src\macos\Study.c /Tc src\settings\settings.c `
  /link $loader user32.lib shell32.lib ole32.lib comdlg32.lib `
  /out:"$bundle\InverterAtlas.exe"

Remove-Item *.obj -ErrorAction SilentlyContinue
& "$bundle\InverterAtlas.exe" --self-test
Write-Host "Built $bundle\InverterAtlas.exe"
