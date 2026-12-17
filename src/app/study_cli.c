/* Portable headless core shared by the Linux and Windows apps.
 *
 * The native windows (GTK/WebKit on Linux, Win32/WebView2 on Windows) are
 * thin shells around this file and the browser HTML. Every decision comes
 * from the same independently written C in ../settings/settings.c through
 * ../macos/Study.c, so the three desktop apps agree with each other and with
 * the browser bench. No manufacturer firmware is compiled in or bundled.
 *
 *   app --decision k prior value pending power restart floor bms variant
 *       prints one JSON array (832 then 833 result), exit 0; bad input exit 2
 *   app --self-test <resource-dir>
 *       checks the three bundled HTML resources and the native decisions,
 *       with no desktop session, exit 0 on success and 1 on failure
 */
#include "study_cli.h"
#include "../macos/Study.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Match App.swift decision(): nine inputs, same bounds, 832 then 833. */
int atlas_format_decision(const long *w, char *out, size_t n) {
    if (w[3] > 1024 || w[7] > 2 || (w[8] != 2 && w[8] != 4)) return 0;
    for (int i = 0; i < 9; i++)
        if (w[i] < 0 || w[i] > 65535) return 0;
    size_t used = 0;
    int ok = snprintf(out, n, "[") > 0;
    for (int rel = 0; rel < 2 && ok; rel++) {
        int release = rel == 0 ? 832 : 833;
        StudyResult r = atlas_decide(release, (uint16_t)w[0], (uint16_t)w[1],
            (uint16_t)w[2], (uint16_t)w[3], (uint16_t)w[4], (uint16_t)w[5],
            (uint16_t)w[6], (uint16_t)w[7], (uint16_t)w[8]);
        used = strlen(out);
        int m = snprintf(out + used, n - used,
            "%s{\"status\":%d,\"after\":%u,\"pending\":%u,\"writes\":[",
            rel ? "," : "", r.status, r.after, r.pending);
        if (m < 0) { ok = 0; break; }
        const uint16_t keys[2] = {r.key1, r.key2}, vals[2] = {r.value1, r.value2};
        for (unsigned i = 0; i < r.changes && i < 2 && ok; i++) {
            used = strlen(out);
            if (snprintf(out + used, n - used, "%s[%u,%u]", i ? "," : "",
                         keys[i], vals[i]) < 0) ok = 0;
        }
        used = strlen(out);
        if (ok && snprintf(out + used, n - used, "]}") < 0) ok = 0;
    }
    used = strlen(out);
    if (!ok || used + 2 >= n) return 0;
    strcat(out, "]");
    return 1;
}

int atlas_decision_cli(int argc, char **argv) {
    long w[9];
    if (argc != 11) goto bad;            /* argv[0], --decision, nine inputs */
    for (int i = 0; i < 9; i++) {
        char *end;
        w[i] = strtol(argv[i + 2], &end, 10);
        if (*end || end == argv[i + 2]) goto bad;
    }
    char buf[256];
    if (!atlas_format_decision(w, buf, sizeof buf)) goto bad;
    printf("%s", buf);
    return 0;
bad:
    fprintf(stderr, "Expected nine valid decimal test inputs.\n");
    return 2;
}

static int has_marker(const char *dir, const char *name, const char *marker) {
    char path[4096];
    if ((size_t)snprintf(path, sizeof path, "%s/%s", dir, name) >= sizeof path)
        return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int found = 0;
    char line[8192];
    while (fgets(line, sizeof line, f))
        if (strstr(line, marker)) { found = 1; break; }
    fclose(f);
    return found;
}

static int writes_match(const long *w, int release, const int pairs[][2], unsigned count) {
    StudyResult r = atlas_decide(release, (uint16_t)w[0], (uint16_t)w[1],
        (uint16_t)w[2], (uint16_t)w[3], (uint16_t)w[4], (uint16_t)w[5],
        (uint16_t)w[6], (uint16_t)w[7], (uint16_t)w[8]);
    if (r.changes != count) return 0;
    const uint16_t keys[2] = {r.key1, r.key2}, vals[2] = {r.value1, r.value2};
    for (unsigned i = 0; i < count; i++)
        if (keys[i] != pairs[i][0] || vals[i] != pairs[i][1]) return 0;
    return 1;
}

static int status_is(const long *w, int release, int status) {
    StudyResult r = atlas_decide(release, (uint16_t)w[0], (uint16_t)w[1],
        (uint16_t)w[2], (uint16_t)w[3], (uint16_t)w[4], (uint16_t)w[5],
        (uint16_t)w[6], (uint16_t)w[7], (uint16_t)w[8]);
    return r.status == status;
}

/* The same assertions as the macOS checkBundle(), kept in step by tests. */
int atlas_self_test(const char *resource_dir) {
    const char *pages[3][2] = {
        {"index.html", "function startAtlas("},
        {"study.html", "id=\"experiment\""},
        {"equipment-room.html", "data-view"},
    };
    for (int i = 0; i < 3; i++)
        if (!has_marker(resource_dir, pages[i][0], pages[i][1])) {
            fprintf(stderr, "Self-test failed: missing or incomplete %s\n", pages[i][0]);
            return 1;
        }
    long change[9] = {0xe403, 0, 9, 10, 6000, 55, 50, 1, 2};
    const int w832[2][2] = {{0xe403, 9}, {0xe20f, 1}};
    const int w833[1][2] = {{0xe403, 9}};
    long range[9] = {0xe403, 0, 24, 0, 6000, 55, 50, 1, 2};
    long sell[9] = {0xe400, 0, 6001, 0, 6000, 55, 50, 1, 2};
    long overflow[9] = {0xe403, 0, 0, 1025, 6000, 55, 50, 1, 2};
    char buf[256];
    if (!writes_match(change, 832, w832, 2) || !writes_match(change, 833, w833, 1) ||
        !status_is(range, 832, 3) || !status_is(range, 833, 0) ||
        !status_is(sell, 832, 3) || !status_is(sell, 833, -1) ||
        atlas_format_decision(overflow, buf, sizeof buf)) {
        fprintf(stderr, "Self-test failed: native controller decision regression\n");
        return 1;
    }
    printf("Desktop app passed \xc2\xb7 three HTML resources and native controller decisions (headless)\n");
    return 0;
}
