#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "boot/boot_verify.h"
#include "boot/crc32.h"
#include "storage/storage.h"

#define SUM_MAX 4096

static void say(char *detail, size_t n, const char *fmt, const char *a) { snprintf(detail, n, fmt, a); }

// A path from the sum file must stay inside the folder
static int path_ok(const char *p) {
    if (!*p || p[0] == '/' || strstr(p, "..") || strchr(p, '\\') || strchr(p, ':')) return 0;
    return 1;
}

// Streams one file and compares size and checksum. FAULT_NONE if they match
static fault_t check_file(const char *root, const char *rel, uint32_t want_crc, uint32_t want_size,
                          char *detail, size_t dn) {
    char path[160];
    snprintf(path, sizeof path, "%s/%s", root, rel);
    storage_status_t st;
    storage_file_t *f = storage_open(path, &st);
    if (!f) {
        say(detail, dn, "%s", rel);
        return st == STORAGE_NOT_FOUND ? FAULT_LAUNCHER_INCOMPLETE : FAULT_CARD_ERROR;
    }
    uint8_t buf[512];
    uint32_t crc = 0, size = 0;
    size_t n;
    while ((n = storage_read(f, buf, sizeof buf)) != 0 && n != (size_t)-1) {
        crc = crc32_update(crc, buf, n);
        size += n;
    }
    storage_close(f);
    say(detail, dn, "%s", rel);
    if (n == (size_t)-1) return FAULT_CARD_ERROR;
    return crc == want_crc && size == want_size ? FAULT_NONE : FAULT_LAUNCHER_CORRUPT;
}

fault_t launcher_verify(const char *root, char *detail, size_t dn) {
    detail[0] = 0;
    char path[160];
    snprintf(path, sizeof path, "%s/launcher.sum", root);

    storage_status_t st;
    storage_file_t *f = storage_open(path, &st);
    if (!f) {
        if (st == STORAGE_NOT_FOUND) {
            // Folder missing, or folder present without a sum? Look for the script itself
            snprintf(path, sizeof path, "%s/launcher.lua", root);
            storage_file_t *l = storage_open(path, &st);
            if (!l) { say(detail, dn, "%s", root); return st == STORAGE_NOT_FOUND ? FAULT_NO_LAUNCHER : FAULT_CARD_ERROR; }
            storage_close(l);
            say(detail, dn, "%s/launcher.sum", root);
            return FAULT_LAUNCHER_UNVERIFIED;
        }
        say(detail, dn, "%s", root);
        return FAULT_CARD_ERROR;
    }
    static char sum[SUM_MAX + 1];
    size_t got = storage_size(f) > SUM_MAX ? (size_t)-1 : storage_read(f, sum, SUM_MAX);
    storage_close(f);
    if (got == (size_t)-1) { say(detail, dn, "%s", "launcher.sum is unreadable or too big"); return FAULT_LAUNCHER_UNVERIFIED; }
    sum[got] = 0;

    int listed_launcher = 0;
    for (char *line = sum, *next; line && *line; line = next) {
        next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *cr = strchr(line, '\r');
        if (cr) *cr = 0;
        if (!*line || *line == '#') continue;

        char *end;
        unsigned long crc = strtoul(line, &end, 16);
        unsigned long size = strtoul(end, &end, 10);
        while (*end == ' ') end++;
        if (end - line < 10 || !path_ok(end)) { say(detail, dn, "bad line in launcher.sum: %s", line); return FAULT_LAUNCHER_UNVERIFIED; }
        if (!strcmp(end, "launcher.lua")) listed_launcher = 1;

        fault_t r = check_file(root, end, (uint32_t)crc, (uint32_t)size, detail, dn);
        if (r != FAULT_NONE) return r;
    }
    if (!listed_launcher) { say(detail, dn, "%s", "launcher.sum does not list launcher.lua"); return FAULT_LAUNCHER_UNVERIFIED; }
    detail[0] = 0;
    return FAULT_NONE;
}
