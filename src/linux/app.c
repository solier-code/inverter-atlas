/* Linux desktop shell for Inverter Atlas.
 *
 * Headless paths (--decision, --self-test) use the shared portable core and
 * need no display, so `make linux-check` runs in CI. The graphical mode is
 * GTK 3 + WebKit2GTK and is compiled only when those libraries are present
 * (-DATLAS_GUI, set by tools/build-linux.sh). The three HTML pages are the
 * same browser build the macOS app shows; no manufacturer firmware is bundled.
 */
#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE 1
#include "../app/study_cli.h"
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef PATH_MAX
#define PATH_MAX 4096
#endif

/* Resolve <dir-of-executable>/resources, mirroring a macOS .app bundle. */
static int resource_dir(char *out, size_t n) {
    char exe[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", exe, sizeof exe - 1);
    if (len <= 0) return 0;
    exe[len] = '\0';
    char *slash = strrchr(exe, '/');
    if (!slash) return 0;
    *slash = '\0';
    return (size_t)snprintf(out, n, "%s/resources", exe) < n;
}

#ifdef ATLAS_GUI
#include <gtk/gtk.h>
#include <webkit2/webkit2.h>
#include <jsc/jsc.h>

static const char *const PAGES[3] = {"index.html", "study.html", "equipment-room.html"};
static char g_resources[PATH_MAX];

/* study.html calls window.webkit.messageHandlers.decision.postMessage(args)
 * and awaits a reply. Evaluate the shared C core and answer the promise. */
static void on_decision(WebKitUserContentManager *m, WebKitScriptMessage *message,
                        gpointer user) {
    (void)m; (void)user;
    JSCValue *value = webkit_script_message_get_js_value(message);
    long w[9];
    int ok = jsc_value_is_array(value);
    for (int i = 0; i < 9 && ok; i++) {
        JSCValue *item = jsc_value_object_get_property_at_index(value, i);
        ok = jsc_value_is_number(item);
        w[i] = ok ? (long)jsc_value_to_double(item) : 0;
    }
    char buf[256];
    const char *reply = "null";
    if (ok && atlas_format_decision(w, buf, sizeof buf)) reply = buf;
    webkit_script_message_reply(message,
        webkit_script_message_reply_new_with_result(
            jsc_value_new_from_json(webkit_script_message_get_js_context(message), reply)));
}

static void on_save(WebKitUserContentManager *m, WebKitScriptMessage *message, gpointer win) {
    (void)m;
    JSCValue *value = webkit_script_message_get_js_value(message);
    if (!jsc_value_is_string(value)) return;
    char *text = jsc_value_to_string(value);
    GtkWidget *dialog = gtk_file_chooser_dialog_new("Save activity", GTK_WINDOW(win),
        GTK_FILE_CHOOSER_ACTION_SAVE, "_Cancel", GTK_RESPONSE_CANCEL,
        "_Save", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "Firmware activity.txt");
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        FILE *f = path ? fopen(path, "wb") : NULL;
        if (f) { fputs(text, f); fclose(f); }
        g_free(path);
    }
    gtk_widget_destroy(dialog);
    g_free(text);
}

static void activate(GtkApplication *app, gpointer data) {
    (void)data;
    GtkWidget *window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Inverter Atlas");
    gtk_window_set_default_size(GTK_WINDOW(window), 1280, 900);

    GtkWidget *stack = gtk_stack_new();
    GtkWidget *switcher = gtk_stack_switcher_new();
    gtk_stack_switcher_set_stack(GTK_STACK_SWITCHER(switcher), GTK_STACK(stack));
    GtkWidget *header = gtk_header_bar_new();
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(header), TRUE);
    gtk_header_bar_set_custom_title(GTK_HEADER_BAR(header), switcher);
    gtk_window_set_titlebar(GTK_WINDOW(window), header);

    const char *titles[3] = {"Firmware package", "Reconstructed C", "3D room"};
    for (int i = 0; i < 3; i++) {
        WebKitUserContentManager *ucm = webkit_user_content_manager_new();
        if (i == 1) {
            webkit_user_content_manager_register_script_message_handler_with_reply(
                ucm, "decision", NULL);
            g_signal_connect(ucm, "script-message-with-reply-received::decision",
                             G_CALLBACK(on_decision), NULL);
        } else if (i == 0) {
            webkit_user_content_manager_register_script_message_handler(ucm, "save", NULL);
            g_signal_connect(ucm, "script-message-received::save",
                             G_CALLBACK(on_save), window);
        }
        GtkWidget *view = webkit_web_view_new_with_user_content_manager(ucm);
        char uri[PATH_MAX + 16];
        snprintf(uri, sizeof uri, "file://%s/%s", g_resources, PAGES[i]);
        webkit_web_view_load_uri(WEBKIT_WEB_VIEW(view), uri);
        gtk_stack_add_titled(GTK_STACK(stack), view, PAGES[i], titles[i]);
    }
    gtk_container_add(GTK_CONTAINER(window), stack);
    gtk_widget_show_all(window);
}

static int run_gui(int argc, char **argv) {
    if (!resource_dir(g_resources, sizeof g_resources)) {
        fprintf(stderr, "Could not locate bundled resources.\n");
        return 1;
    }
    GtkApplication *app = gtk_application_new("org.inverter-atlas.research",
                                              G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
#endif /* ATLAS_GUI */

int main(int argc, char **argv) {
    if (argc >= 2 && strcmp(argv[1], "--decision") == 0)
        return atlas_decision_cli(argc, argv);
    if (argc >= 2 && strcmp(argv[1], "--self-test") == 0) {
        char dir[PATH_MAX];
        const char *res = argc >= 3 ? argv[2] : (resource_dir(dir, sizeof dir) ? dir : ".");
        return atlas_self_test(res);
    }
#ifdef ATLAS_GUI
    return run_gui(argc, argv);
#else
    fprintf(stderr, "Built without a GUI (GTK/WebKit2GTK not found). "
                    "Use --self-test or --decision, or rebuild with the libraries installed.\n");
    return 1;
#endif
}
