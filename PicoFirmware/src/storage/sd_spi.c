// microSD card in SPI mode on the bus it shares with the screen and the touch controller, as the
// disk layer for FatFs (lib/fatfs). Written from the SD Physical Layer spec and ChaN's FatFs
// notes. NOT YET RUN ON THE BOARD (doc/spec/boot.md, item 3).
//
// Bus rules: the screen and touch chip selects are raised before every transfer, the clock is
// set for the card, and the screen's speed is restored afterwards. Nothing else may use spi1
// while a function here runs. Core 1 owns the bus in the final design (multicore.md, section 6)
#include <string.h>
#include "pico/stdlib.h"
#include "hardware/spi.h"
#include "ff.h"
#include "diskio.h"
#include "display/display.h"
#include "boot/supervisor.h"

#define SD_SPI      spi1
#define PIN_MISO    12
#define PIN_LCD_CS  9
#define PIN_TP_CS   16
#define PIN_SD_CS   22

#ifndef SD_SPI_BAUD
#define SD_SPI_BAUD (12 * 1000 * 1000)   // breadboard-safe. Raise once soldered, if the card allows
#endif
#define SD_INIT_BAUD 400000              // the card must be started at 400 kHz or less

#define CMD0   0
#define CMD1   1
#define CMD8   8
#define CMD9   9
#define CMD12  12
#define CMD16  16
#define CMD17  17
#define CMD18  18
#define CMD24  24
#define CMD55  55
#define CMD58  58
#define ACMD41 (0x80 | 41)

static bool ready;            // initialised
static bool block_addressed;  // SDHC and SDXC: the address is a sector number, not a byte offset
static DWORD sector_count;

static uint8_t xfer(uint8_t b) {
    uint8_t r;
    spi_write_read_blocking(SD_SPI, &b, &r, 1);
    return r;
}

static void select_card(void) {
    gpio_put(PIN_LCD_CS, 1);
    gpio_put(PIN_TP_CS, 1);
    gpio_put(PIN_SD_CS, 0);
}

// Raises CS and clocks 8 more times: the card lets go of MISO only on a clock after CS is high
static void release_card(void) {
    gpio_put(PIN_SD_CS, 1);
    xfer(0xFF);
}

static bool wait_ready(uint32_t ms) {
    absolute_time_t end = make_timeout_time_ms(ms);
    do {
        if (xfer(0xFF) == 0xFF) return true;
    } while (!time_reached(end));
    return false;
}

// Sends a command and returns the R1 response, or 0xFF if the card did not answer. Leaves the
// card selected, because data may follow: the caller calls release_card()
static uint8_t send_cmd(uint8_t cmd, uint32_t arg) {
    if (cmd & 0x80) {                         // ACMD: CMD55 first
        uint8_t r = send_cmd(CMD55, 0);
        if (r > 1) return r;
        cmd &= 0x7F;
    }
    select_card();
    if (cmd != CMD0 && !wait_ready(500)) return 0xFF;

    uint8_t frame[6] = { 0x40 | cmd, arg >> 24, arg >> 16, arg >> 8, arg, 0x01 };
    if (cmd == CMD0) frame[5] = 0x95;         // the only commands whose CRC is checked in SPI mode
    if (cmd == CMD8) frame[5] = 0x87;
    spi_write_blocking(SD_SPI, frame, 6);
    if (cmd == CMD12) xfer(0xFF);             // a stuff byte follows a stop command

    uint8_t r = 0xFF;
    for (int i = 0; i < 10 && (r = xfer(0xFF)) & 0x80; i++) {}
    return r;
}

static bool read_data(uint8_t *buf, size_t n) {
    absolute_time_t end = make_timeout_time_ms(200);
    uint8_t token;
    while ((token = xfer(0xFF)) == 0xFF && !time_reached(end)) {}
    if (token != 0xFE) return false;
    spi_read_blocking(SD_SPI, 0xFF, buf, n);
    xfer(0xFF);                               // the 16 bit CRC, ignored
    xfer(0xFF);
    return true;
}

static bool card_init(void) {
    gpio_set_function(PIN_MISO, GPIO_FUNC_SPI);
    gpio_pull_up(PIN_MISO);                   // no card: MISO reads all ones, so the init fails cleanly
    spi_set_baudrate(SD_SPI, SD_INIT_BAUD);

    gpio_put(PIN_SD_CS, 1);
    for (int i = 0; i < 10; i++) xfer(0xFF);  // 80 clocks with CS high wakes the card

    bool ok = false;
    for (int i = 0; i < 5 && !ok; i++) ok = send_cmd(CMD0, 0) == 0x01;   // idle state
    if (!ok) { release_card(); return false; }

    absolute_time_t end = make_timeout_time_ms(1500);
    bool v2 = false;
    if (send_cmd(CMD8, 0x1AA) == 0x01) {
        uint8_t r7[4];
        for (int i = 0; i < 4; i++) r7[i] = xfer(0xFF);
        if (r7[2] != 0x01 || r7[3] != 0xAA) { release_card(); return false; }   // voltage not accepted
        v2 = true;
    }
    ok = false;
    while (!ok && !time_reached(end)) {
        heartbeat();
        ok = send_cmd(ACMD41, v2 ? 0x40000000 : 0) == 0;
        if (!ok) sleep_ms(10);
    }
    if (!ok) { release_card(); return false; }

    block_addressed = false;
    if (v2 && send_cmd(CMD58, 0) == 0) {
        uint8_t ocr[4];
        for (int i = 0; i < 4; i++) ocr[i] = xfer(0xFF);
        block_addressed = ocr[0] & 0x40;      // CCS bit
    }
    if (!block_addressed && send_cmd(CMD16, 512) != 0) { release_card(); return false; }

    // Size, from the CSD register
    uint8_t csd[16];
    sector_count = 0;
    if (send_cmd(CMD9, 0) == 0 && read_data(csd, 16)) {
        if ((csd[0] >> 6) == 1) {
            sector_count = (((DWORD)(csd[7] & 0x3F) << 16) | (csd[8] << 8) | csd[9]) + 1;
            sector_count <<= 10;
        } else {
            int n = (csd[5] & 15) + ((csd[10] & 128) >> 7) + ((csd[9] & 3) << 1) + 2;
            DWORD c_size = (csd[8] >> 6) + ((DWORD)csd[7] << 2) + ((DWORD)(csd[6] & 3) << 10) + 1;
            sector_count = c_size << (n - 9);
        }
    }
    release_card();
    return true;
}

// Every public entry point takes the bus for the card and gives it back to the screen
static void bus_take(void) { spi_set_baudrate(SD_SPI, SD_SPI_BAUD); }
static void bus_give(void) { release_card(); spi_set_baudrate(SD_SPI, LCD_SPI_BAUD); }

// Forgets the card, so the next mount starts it again. Called before every mount: a card that was
// taken out and put back, or inserted after boot, is only found by a fresh start-up
void sd_spi_reset(void) { ready = false; }

DSTATUS disk_status(BYTE pdrv) { return pdrv == 0 && ready ? 0 : STA_NOINIT; }

DSTATUS disk_initialize(BYTE pdrv) {
    if (pdrv != 0) return STA_NOINIT;
    ready = card_init();
    if (ready) bus_take();
    bus_give();
    return ready ? 0 : STA_NOINIT;
}

DRESULT disk_read(BYTE pdrv, BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !ready) return RES_NOTRDY;
    bus_take();
    DRESULT res = RES_OK;
    uint32_t addr = block_addressed ? sector : sector * 512;
    if (count == 1) {
        if (send_cmd(CMD17, addr) != 0 || !read_data(buff, 512)) res = RES_ERROR;
    } else if (send_cmd(CMD18, addr) == 0) {
        for (UINT i = 0; i < count && res == RES_OK; i++, buff += 512)
            if (!read_data(buff, 512)) res = RES_ERROR;
        send_cmd(CMD12, 0);
    } else {
        res = RES_ERROR;
    }
    bus_give();
    heartbeat();
    return res;
}

DRESULT disk_write(BYTE pdrv, const BYTE *buff, LBA_t sector, UINT count) {
    if (pdrv != 0 || !ready) return RES_NOTRDY;
    bus_take();
    DRESULT res = RES_OK;
    for (UINT i = 0; i < count && res == RES_OK; i++, buff += 512) {
        uint32_t addr = block_addressed ? sector + i : (sector + i) * 512;
        if (send_cmd(CMD24, addr) != 0) { res = RES_ERROR; break; }
        xfer(0xFE);
        spi_write_blocking(SD_SPI, buff, 512);
        xfer(0xFF);                           // CRC, ignored
        xfer(0xFF);
        if ((xfer(0xFF) & 0x1F) != 0x05 || !wait_ready(500)) res = RES_ERROR;
        release_card();
    }
    bus_give();
    heartbeat();
    return res;
}

DRESULT disk_ioctl(BYTE pdrv, BYTE cmd, void *buff) {
    if (pdrv != 0 || !ready) return RES_NOTRDY;
    switch (cmd) {
    case CTRL_SYNC: {
        bus_take();
        select_card();
        bool ok = wait_ready(500);
        bus_give();
        return ok ? RES_OK : RES_ERROR;
    }
    case GET_SECTOR_COUNT: *(LBA_t *)buff = sector_count; return sector_count ? RES_OK : RES_ERROR;
    case GET_BLOCK_SIZE:   *(DWORD *)buff = 1; return RES_OK;
    default:               return RES_PARERR;
    }
}
