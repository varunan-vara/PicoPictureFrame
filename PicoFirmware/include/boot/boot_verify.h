#ifndef BOOT_VERIFY_H
#define BOOT_VERIFY_H

#include <stddef.h>
#include "boot/fault.h"

// Checks a launcher folder on the card against its launcher.sum before any of it runs. No
// hardware calls: it only uses storage.h, so tests/test_boot_verify.c runs it on a laptop.
//
// launcher.sum has one line per file: `<crc32 as 8 hex digits> <size in bytes> <path>`, paths
// relative to the folder, '/' separators. Lines starting with # are comments. launcher.lua must
// be listed. scripts/package_launcher.py writes the file.
//
// Returns FAULT_NONE if every listed file is present with the right size and checksum. Otherwise
// the fault, with the file or reason in detail
fault_t launcher_verify(const char *root, char *detail, size_t detail_len);

#endif
