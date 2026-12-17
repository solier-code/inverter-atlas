#ifndef ATLAS_WEBVIEW_HOST_H
#define ATLAS_WEBVIEW_HOST_H

// Implemented in webview_host.cpp. Opens the native window, hosts the three
// HTML pages from resourceDir in a WebView2 control, and bridges the study
// and save message handlers to the shared C core. Returns a process exit
// code once the window closes. Compiled only in the -DATLAS_GUI build.
int CreateAtlasWindow(const char *resourceDir);

#endif
