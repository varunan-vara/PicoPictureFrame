#ifndef FAULT_H
#define FAULT_H

// Everything that can stop the firmware from reaching the launcher. The fault screen shows the
// text for the code, plus a detail line (a file name, a Lua error message)
typedef enum {
    FAULT_NONE = 0,
    FAULT_NO_CARD,              // the card did not answer
    FAULT_NO_FILESYSTEM,        // the card is not FAT32 (or is exFAT)
    FAULT_CARD_ERROR,           // the card answers but reading it fails
    FAULT_NO_LAUNCHER,          // card is fine, no launcher folder on it
    FAULT_LAUNCHER_UNVERIFIED,  // the launcher has no checksum list, so it cannot be trusted
    FAULT_LAUNCHER_INCOMPLETE,  // a file the checksum list names is missing
    FAULT_LAUNCHER_CORRUPT,     // a file does not match its checksum
    FAULT_LAUNCHER_LOAD,        // a script does not compile
    FAULT_LAUNCHER_CRASHED,     // the launcher raised an error, ran out of memory or ran too long
    FAULT_CRASH_LOOP,           // the board kept resetting while it ran the launcher
    FAULT_COUNT
} fault_t;

typedef struct {
    const char *title;          // a few words
    const char *what;           // one sentence: what happened
    const char *fix;            // one sentence: what to do
} fault_info_t;

const fault_info_t *fault_info(fault_t f);

#endif
