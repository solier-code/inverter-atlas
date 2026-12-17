// Windows desktop shell for Inverter Atlas.
//
// Built as a console-subsystem program so the headless paths (--decision,
// --self-test) print normally and `make windows-check` works in CI. Those
// paths call the shared portable core in ..\app\study_cli.c; the decisions
// are identical to the macOS and Linux apps. The graphical mode (compiled
// with -DATLAS_GUI, requiring the Windows SDK and the WebView2 SDK) hosts the
// same three browser HTML pages in a WebView2 control. No manufacturer
// firmware is compiled in or bundled.
#include <stdio.h>
#include <string.h>

extern "C" {
#include "../app/study_cli.h"
}

#ifdef _WIN32
#include <windows.h>

// <exe directory>\resources, mirroring the macOS .app layout.
static bool resource_dir(char *out, size_t n) {
    wchar_t exe[MAX_PATH];
    DWORD len = GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) return false;
    wchar_t *slash = wcsrchr(exe, L'\\');
    if (!slash) return false;
    *slash = L'\0';
    char narrow[MAX_PATH];
    int m = WideCharToMultiByte(CP_UTF8, 0, exe, -1, narrow, MAX_PATH, NULL, NULL);
    if (m == 0) return false;
    return (size_t)snprintf(out, n, "%s\\resources", narrow) < n;
}
#else
static bool resource_dir(char *out, size_t n) {
    return (size_t)snprintf(out, n, "resources") < n;
}
#endif

#ifdef ATLAS_GUI
// The GUI is isolated here so the headless build needs no WebView2 headers.
#include "webview_host.h"   // CreateAtlasWindow(resourceDir): see build-windows.ps1
#endif

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--decision") == 0)
        return atlas_decision_cli(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "--self-test") == 0) {
        char dir[1024];
        const char *res = argc >= 3 ? argv[2]
                        : (resource_dir(dir, sizeof dir) ? dir : ".");
        return atlas_self_test(res);
    }
#ifdef ATLAS_GUI
    char dir[1024];
    if (!resource_dir(dir, sizeof dir)) {
        fprintf(stderr, "Could not locate bundled resources.\n");
        return 1;
    }
    return CreateAtlasWindow(dir);   // blocks until the window closes
#else
    fprintf(stderr, "Built without a GUI (WebView2 SDK not linked). "
                    "Use --self-test or --decision, or build with "
                    "tools/build-windows.ps1 for the WebView2 app.\n");
    return 1;
#endif
}
