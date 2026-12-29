// storage.h on the laptop's disk, for the boot tests. fake_storage_root is the "card"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "storage/storage.h"

char fake_storage_root[256];

struct storage_file { FILE *fp; uint32_t size; };

const char *storage_status_text(storage_status_t s) { (void)s; return "fake"; }
storage_status_t storage_mount(void) { return STORAGE_OK; }

storage_file_t *storage_open(const char *path, storage_status_t *status) {
    char full[512];
    snprintf(full, sizeof full, "%s/%s", fake_storage_root, path);
    FILE *fp = fopen(full, "rb");
    if (status) *status = fp ? STORAGE_OK : STORAGE_NOT_FOUND;
    if (!fp) return NULL;
    storage_file_t *f = malloc(sizeof *f);
    f->fp = fp;
    fseek(fp, 0, SEEK_END);
    f->size = (uint32_t)ftell(fp);
    fseek(fp, 0, SEEK_SET);
    return f;
}
uint32_t storage_size(const storage_file_t *f) { return f->size; }
size_t storage_read(storage_file_t *f, void *buf, size_t n) { return fread(buf, 1, n, f->fp); }
void storage_close(storage_file_t *f) { if (f) { fclose(f->fp); free(f); } }

storage_status_t storage_list(const char *dir, storage_list_cb cb, void *user) {
    char full[512];
    snprintf(full, sizeof full, "%s/%s", fake_storage_root, dir);
    DIR *d = opendir(full);
    if (!d) return STORAGE_NOT_FOUND;
    for (struct dirent *e; (e = readdir(d));)
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) cb(e->d_name, e->d_type == DT_DIR, user);
    closedir(d);
    return STORAGE_OK;
}
