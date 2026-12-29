#ifndef CRC32_H
#define CRC32_H

#include <stddef.h>
#include <stdint.h>

// Standard CRC-32 (the one zlib and Python's zlib.crc32 compute). Start with crc = 0 and feed the
// result back in for the next chunk
uint32_t crc32_update(uint32_t crc, const void *data, size_t len);

#endif
