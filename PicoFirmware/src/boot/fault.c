#include "boot/fault.h"

static const fault_info_t infos[FAULT_COUNT] = {
    [FAULT_NONE]                = { "OK", "Nothing is wrong.", "" },
    [FAULT_NO_CARD]             = { "No SD card", "The SD card did not answer. It may be missing or not fully pushed in.",
                                    "Insert the card. This screen checks again every few seconds." },
    [FAULT_NO_FILESYSTEM]       = { "Card not readable", "The card has no FAT32 file system. Cards over 32 GB are often exFAT, which is not supported.",
                                    "Format the card as FAT32 and copy the SD card files onto it." },
    [FAULT_CARD_ERROR]          = { "Card error", "The card answers, but reading it fails.",
                                    "Re-seat the card. If it keeps failing, try another card." },
    [FAULT_NO_LAUNCHER]         = { "No launcher", "The card has no system/launcher folder.",
                                    "Copy the contents of the sdcard folder onto the card." },
    [FAULT_LAUNCHER_UNVERIFIED] = { "Launcher unchecked", "The launcher folder has no launcher.sum checksum list, so it was not run.",
                                    "Rebuild the card files with scripts/package_launcher.py." },
    [FAULT_LAUNCHER_INCOMPLETE] = { "Launcher incomplete", "A file listed in launcher.sum is missing.",
                                    "Copy the launcher folder onto the card again." },
    [FAULT_LAUNCHER_CORRUPT]    = { "Launcher damaged", "A launcher file does not match its checksum. The copy was cut short or the card is failing.",
                                    "Copy the launcher folder onto the card again." },
    [FAULT_LAUNCHER_LOAD]       = { "Launcher script error", "A launcher script does not compile.",
                                    "Fix the script named below, or restore the launcher from a release." },
    [FAULT_LAUNCHER_CRASHED]    = { "Launcher crashed", "The launcher stopped with an error.",
                                    "The message is below. Restore the launcher from a release if it keeps happening." },
    [FAULT_CRASH_LOOP]          = { "Restart loop", "The board reset itself several times in a row while running the launcher.",
                                    "Power cycle to try again. If it repeats, restore the launcher on the card." },
};

const fault_info_t *fault_info(fault_t f) { return &infos[f >= 0 && f < FAULT_COUNT ? f : FAULT_NONE]; }
