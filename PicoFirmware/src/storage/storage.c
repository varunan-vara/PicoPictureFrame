// Files on the SD card, on top of FatFs. See storage.h
#include <string.h>
#include "ff.h"
#include "storage/storage.h"
#include "boot/supervisor.h"

#define MAX_OPEN 4

struct storage_file { FIL fil; bool used; };

void sd_spi_reset(void);                  // sd_spi.c

static FATFS fs;
static bool mounted;
static storage_file_t files[MAX_OPEN];

const char *storage_status_text(storage_status_t s) {
    switch (s) {
    case STORAGE_OK:            return "ok";
    case STORAGE_NO_CARD:       return "no card answered";
    case STORAGE_NO_FILESYSTEM: return "no FAT file system on the card";
    case STORAGE_IO_ERROR:      return "read error";
    case STORAGE_NOT_FOUND:     return "not found";
    case STORAGE_TOO_BIG:       return "too big";
    }
    return "?";
}

static storage_status_t from_fresult(FRESULT r) {
    switch (r) {
    case FR_OK:                      return STORAGE_OK;
    case FR_NOT_READY:
    case FR_NOT_ENABLED:             return STORAGE_NO_CARD;
    case FR_NO_FILESYSTEM:           return STORAGE_NO_FILESYSTEM;
    case FR_NO_FILE: case FR_NO_PATH:
    case FR_INVALID_NAME:            return STORAGE_NOT_FOUND;
    default:                         return STORAGE_IO_ERROR;
    }
}

storage_status_t storage_mount(void) {
    for (int i = 0; i < MAX_OPEN; i++) files[i].used = false;
    f_unmount("");
    mounted = false;
    sd_spi_reset();                           // forces a fresh card start-up on the mount below
    FRESULT r = f_mount(&fs, "", 1);
    mounted = r == FR_OK;
    return from_fresult(r);
}

storage_file_t *storage_open(const char *path, storage_status_t *status) {
    storage_status_t dummy;
    if (!status) status = &dummy;
    if (!mounted) { *status = STORAGE_NO_CARD; return NULL; }
    for (int i = 0; i < MAX_OPEN; i++) {
        if (files[i].used) continue;
        FRESULT r = f_open(&files[i].fil, path, FA_READ);
        *status = from_fresult(r);
        if (r != FR_OK) return NULL;
        files[i].used = true;
        return &files[i];
    }
    *status = STORAGE_TOO_BIG;                // out of file slots: a bug in the caller
    return NULL;
}

uint32_t storage_size(const storage_file_t *f) { return f_size(&f->fil); }

size_t storage_read(storage_file_t *f, void *buf, size_t n) {
    UINT got = 0;
    if (f_read(&f->fil, buf, n, &got) != FR_OK) return (size_t)-1;
    heartbeat();
    return got;
}

void storage_close(storage_file_t *f) {
    if (!f || !f->used) return;
    f_close(&f->fil);
    f->used = false;
}

storage_status_t storage_list(const char *dir, storage_list_cb cb, void *user) {
    if (!mounted) return STORAGE_NO_CARD;
    DIR d;
    FRESULT r = f_opendir(&d, dir);
    if (r != FR_OK) return from_fresult(r);
    FILINFO info;
    while (f_readdir(&d, &info) == FR_OK && info.fname[0]) cb(info.fname, info.fattrib & AM_DIR, user);
    f_closedir(&d);
    return STORAGE_OK;
}
