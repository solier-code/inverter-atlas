// WebView2 host for the Windows app. Requires the Windows SDK and the
// Microsoft.Web.WebView2 SDK (see tools/build-windows.ps1); it is not built
// in the headless CI path. The three pages are the same browser build the
// macOS and Linux apps show. study.html was written for the WKWebView
// message API (window.webkit.messageHandlers.<name>.postMessage), so a small
// shim maps that onto WebView2's window.chrome.webview channel, including a
// promise reply for the "decision" handler. Every decision is computed by the
// shared C core, so results match the other platforms.
#include "webview_host.h"
#include <windows.h>
#include <wrl.h>
#include <wil/com.h>
#include <WebView2.h>
#include <shlwapi.h>
#include <string>
#include <cstdio>

extern "C" {
#include "../app/study_cli.h"
}

using namespace Microsoft::WRL;

namespace {

wil::com_ptr<ICoreWebView2Controller> g_controller;
wil::com_ptr<ICoreWebView2> g_webview;
std::wstring g_resources;

const wchar_t *const kPages[3] = {L"index.html", L"study.html", L"equipment-room.html"};

// Define window.webkit.messageHandlers.{decision,save} on top of WebView2.
// decision returns a promise resolved when the host posts back the matching id.
const wchar_t *kShim = LR"JS(
(function () {
  if (window.webkit && window.webkit.messageHandlers) return;
  const pending = new Map();
  let seq = 0;
  window.chrome.webview.addEventListener('message', function (e) {
    const m = e.data;
    if (m && typeof m.id === 'number' && pending.has(m.id)) {
      const r = pending.get(m.id); pending.delete(m.id);
      r(m.result);
    }
  });
  const make = function (name) {
    return { postMessage: function (body) {
      const id = ++seq;
      window.chrome.webview.postMessage({ id: id, handler: name, body: body });
      return new Promise(function (resolve) { pending.set(id, resolve); });
    }};
  };
  window.webkit = { messageHandlers: { decision: make('decision'), save: make('save') } };
})();
)JS";

std::wstring widen(const char *s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    std::wstring w(n ? n - 1 : 0, L'\0');
    if (n) MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    return w;
}

std::string narrow(const wchar_t *s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    std::string a(n ? n - 1 : 0, '\0');
    if (n) WideCharToMultiByte(CP_UTF8, 0, s, -1, &a[0], n, nullptr, nullptr);
    return a;
}

void Navigate(int index) {
    std::wstring uri = L"file:///" + g_resources + L"\\" + kPages[index];
    if (g_webview) g_webview->Navigate(uri.c_str());
}

// Parse the shim envelope {"id":N,"handler":"decision","body":[...9 ints...]}.
// A tiny hand parser avoids a JSON dependency; inputs are our own shim's.
bool ParseEnvelope(const std::wstring &json, int &id, std::wstring &handler, long body[9], int &count) {
    std::string s = narrow(json.c_str());
    size_t p = s.find("\"id\"");
    if (p == std::string::npos) return false;
    id = atoi(s.c_str() + s.find(':', p) + 1);
    size_t h = s.find("\"handler\"");
    if (h == std::string::npos) return false;
    size_t q1 = s.find('"', s.find(':', h) + 1);
    size_t q2 = s.find('"', q1 + 1);
    handler = widen(s.substr(q1 + 1, q2 - q1 - 1).c_str());
    count = 0;
    size_t b = s.find('[');
    if (b != std::string::npos) {
        const char *c = s.c_str() + b + 1;
        while (count < 9) {
            while (*c == ' ' || *c == ',') c++;
            if (*c == ']' || *c == '\0') break;
            char *end;
            body[count++] = strtol(c, &end, 10);
            c = end;
        }
    }
    return true;
}

void OnWebMessage(const std::wstring &json) {
    int id = 0, count = 0;
    long body[9];
    std::wstring handler;
    if (!ParseEnvelope(json, id, handler, body, count)) return;

    if (handler == L"decision" && count == 9) {
        char decision[256];
        const char *result = atlas_format_decision(body, decision, sizeof decision) ? decision : "null";
        std::string reply = "{\"id\":" + std::to_string(id) + ",\"result\":" + result + "}";
        g_webview->PostWebMessageAsJson(widen(reply.c_str()).c_str());
    } else if (handler == L"save") {
        // body text arrives as a JSON string; the shim wraps it, so re-read it.
        size_t pos = narrow(json.c_str()).find("\"body\":\"");
        OPENFILENAMEW ofn = {};
        wchar_t path[MAX_PATH] = L"Firmware activity.txt";
        ofn.lStructSize = sizeof ofn;
        ofn.lpstrFile = path;
        ofn.nMaxFile = MAX_PATH;
        ofn.Flags = OFN_OVERWRITEPROMPT;
        if (pos != std::string::npos && GetSaveFileNameW(&ofn)) {
            // The page controls the exact text; we persist it verbatim.
            std::string s = narrow(json.c_str());
            size_t a = s.find("\"body\":\"") + 8, e = s.rfind('"');
            std::string text = s.substr(a, e - a);
            FILE *f = _wfopen(path, L"wb");
            if (f) { fwrite(text.data(), 1, text.size(), f); fclose(f); }
        }
        std::string ack = "{\"id\":" + std::to_string(id) + ",\"result\":null}";
        g_webview->PostWebMessageAsJson(widen(ack.c_str()).c_str());
    }
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_SIZE:
        if (g_controller) {
            RECT r; GetClientRect(hwnd, &r);
            r.top += 40;  // leave room for the mode buttons
            g_controller->put_Bounds(r);
        }
        return 0;
    case WM_COMMAND:
        if (HIWORD(wp) == BN_CLICKED) {
            int id = LOWORD(wp);
            if (id >= 1 && id <= 3) Navigate(id - 1);
        }
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

} // namespace

int CreateAtlasWindow(const char *resourceDir) {
    g_resources = widen(resourceDir);

    WNDCLASSW wc = {};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"InverterAtlas";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassW(&wc);

    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"Inverter Atlas",
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1280, 920,
        nullptr, nullptr, wc.hInstance, nullptr);
    const wchar_t *labels[3] = {L"Firmware package", L"Reconstructed C", L"3D room"};
    for (int i = 0; i < 3; i++)
        CreateWindowW(L"BUTTON", labels[i], WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
            10 + i * 160, 8, 150, 26, hwnd, (HMENU)(INT_PTR)(i + 1), wc.hInstance, nullptr);
    ShowWindow(hwnd, SW_SHOW);

    CreateCoreWebView2EnvironmentWithOptions(nullptr, nullptr, nullptr,
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [hwnd](HRESULT, ICoreWebView2Environment *env) -> HRESULT {
                env->CreateCoreWebView2Controller(hwnd,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [hwnd](HRESULT, ICoreWebView2Controller *controller) -> HRESULT {
                            if (!controller) return S_OK;
                            g_controller = controller;
                            g_controller->get_CoreWebView2(&g_webview);
                            g_webview->AddScriptToExecuteOnDocumentCreated(kShim, nullptr);
                            EventRegistrationToken token;
                            g_webview->add_WebMessageReceived(
                                Callback<ICoreWebView2WebMessageReceivedEventHandler>(
                                    [](ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *args) -> HRESULT {
                                        wil::unique_cotaskmem_string json;
                                        if (SUCCEEDED(args->get_WebMessageAsJson(&json)))
                                            OnWebMessage(json.get());
                                        return S_OK;
                                    }).Get(), &token);
                            RECT r; GetClientRect(hwnd, &r); r.top += 40;
                            g_controller->put_Bounds(r);
                            Navigate(0);
                            return S_OK;
                        }).Get());
                return S_OK;
            }).Get());

    MSG msg;
    while (GetMessageW(&msg, nullptr, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}
