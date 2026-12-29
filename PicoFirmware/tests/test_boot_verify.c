// Host test for the boot checks: crc32, launcher.sum verification, fault texts.
// cc -std=c11 -Wall -Wextra -Iinclude tests/test_boot_verify.c tests/fake_storage.c src/boot/boot_verify.c \
//    src/boot/crc32.c src/boot/fault.c -o /tmp/test_boot_verify
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "boot/boot_verify.h"
#include "boot/crc32.h"

extern char fake_storage_root[256];
static int failures;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); failures++; } } while (0)

static void put(const char *rel, const char *text) {
    char path[512];
    snprintf(path, sizeof path, "%s/%s", fake_storage_root, rel);
    for (char *p = strchr(path + strlen(fake_storage_root) + 1, '/'); p; p = strchr(p + 1, '/')) {
        *p = 0; mkdir(path, 0755); *p = '/';
    }
    FILE *f = fopen(path, "wb");
    fputs(text, f);
    fclose(f);
}

static void sum_line(char *out, const char *rel, const char *text) {
    sprintf(out + strlen(out), "%08x %zu %s\n", crc32_update(0, text, strlen(text)), strlen(text), rel);
}

static fault_t verify(char *detail) { return launcher_verify("system/launcher", detail, 128); }

int main(void) {
    CHECK(crc32_update(0, "123456789", 9) == 0xCBF43926u);                       // the standard check value
    CHECK(crc32_update(crc32_update(0, "1234", 4), "56789", 5) == 0xCBF43926u);  // chunked

    strcpy(fake_storage_root, "/tmp/pfb_card_XXXXXX");
    CHECK(mkdtemp(fake_storage_root));
    char detail[128], sum[1024];

    CHECK(verify(detail) == FAULT_NO_LAUNCHER);

    put("system/launcher/launcher.lua", "print('hi')\n");
    CHECK(verify(detail) == FAULT_LAUNCHER_UNVERIFIED);                          // script but no sum

    sum[0] = 0;
    strcat(sum, "# comment\n");
    sum_line(sum, "launcher.lua", "print('hi')\n");
    sum_line(sum, "themes/default-blue.lua", "return {}\n");
    put("system/launcher/launcher.sum", sum);
    CHECK(verify(detail) == FAULT_LAUNCHER_INCOMPLETE && !strcmp(detail, "themes/default-blue.lua"));

    put("system/launcher/themes/default-blue.lua", "return {}\n");
    CHECK(verify(detail) == FAULT_NONE);

    put("system/launcher/themes/default-blue.lua", "return {x}\n");               // same size is not enough...
    CHECK(verify(detail) == FAULT_LAUNCHER_CORRUPT);
    put("system/launcher/themes/default-blue.lua", "return {}\n");
    CHECK(verify(detail) == FAULT_NONE);
    put("system/launcher/themes/default-blue.lua", "return {}\n\n");              // ...and neither is a longer file
    CHECK(verify(detail) == FAULT_LAUNCHER_CORRUPT);

    put("system/launcher/launcher.sum", "00000000 1 ../../etc/passwd\n");        // escapes the folder
    CHECK(verify(detail) == FAULT_LAUNCHER_UNVERIFIED);
    put("system/launcher/launcher.sum", "garbage\n");
    CHECK(verify(detail) == FAULT_LAUNCHER_UNVERIFIED);
    sum[0] = 0;
    sum_line(sum, "themes/default-blue.lua", "return {}\n\n");
    put("system/launcher/launcher.sum", sum);                                      // valid, but no launcher.lua in it
    CHECK(verify(detail) == FAULT_LAUNCHER_UNVERIFIED);
    put("system/launcher/launcher.sum", "");
    CHECK(verify(detail) == FAULT_LAUNCHER_UNVERIFIED);

    for (int f = 0; f < FAULT_COUNT; f++) {
        const fault_info_t *i = fault_info((fault_t)f);
        CHECK(i->title[0] && i->what[0] && (f == FAULT_NONE || i->fix[0]));
    }

    char cmd[300];
    snprintf(cmd, sizeof cmd, "rm -rf %s", fake_storage_root);
    CHECK(system(cmd) == 0);
    printf(failures ? "FAILED\n" : "boot verify tests passed\n");
    return failures != 0;
}
