#ifndef STORAGE_H
#define STORAGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Files on the SD card. The only module that includes FatFs, so the boot logic (which is tested
// on a laptop against a fake) never sees it. Paths use '/', relative to the card root, with no
// leading slash: "system/launcher/launcher.lua"

typedef enum {
    STORAGE_OK = 0,
    STORAGE_NO_CARD,        // the card did not answer: missing, loose, or dead
    STORAGE_NO_FILESYSTEM,  // the card answers but has no FAT file system (or it is exFAT)
    STORAGE_IO_ERROR,       // a read failed or the file system is damaged
    STORAGE_NOT_FOUND,
    STORAGE_TOO_BIG
} storage_status_t;

const char *storage_status_text(storage_status_t s);

// Starts the card and mounts it. Safe to call again after a failure: it starts from scratch, so a
// card put in later is found
storage_status_t storage_mount(void);

typedef struct storage_file storage_file_t;

// A small fixed number of files can be open at once (4). NULL on failure, with the reason in *status
storage_file_t *storage_open(const char *path, storage_status_t *status);
uint32_t storage_size(const storage_file_t *f);
// Reads up to n bytes. Returns how many it got (0 at the end of the file), or (size_t)-1 on an error
size_t storage_read(storage_file_t *f, void *buf, size_t n);
void storage_close(storage_file_t *f);

// Calls cb(name, is_dir, user) for each entry in a folder. Returns the status of opening it
typedef void (*storage_list_cb)(const char *name, bool is_dir, void *user);
storage_status_t storage_list(const char *dir, storage_list_cb cb, void *user);

#endif
