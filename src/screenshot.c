/*
 * PSPLINK
 * -----------------------------------------------------------------------
 * Licensed under the BSD license, see LICENSE in PSPLINK root for details.
 *
 * bitmap.c - PSPLINK kernel module bitmap code
 *
 * Copyright (c) 2005 James F <tyranid@gmail.com>
 *
 * $HeadURL: svn://svn.ps2dev.org/psp/trunk/psplink/psplink/bitmap.c $
 * $Id: bitmap.c 1622 2005-12-27 19:29:57Z tyranid $
 */

#include <pspdisplay.h>
#include <pspdisplay_kernel.h>
#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "common.h"
#include "file_buffer.h"
#include "game_pause.h"
#include "plugin.h"
#include "screenshot.h"

unsigned char screen_time = 0;
unsigned int screen_no = 0;
unsigned char screen_path[64] = {0};

#define BMP_ID "BM"
#define BMP_WIDTH 480
#define BMP_HEIGHT 272
#define BMP_BYTES_PER_PIXEL 3
#define BMP_ROW_BYTES (BMP_WIDTH * BMP_BYTES_PER_PIXEL)
#define BMP_PIXELS_PER_METER 2834 // 72 dpi
#define FRAME_STRIDE_PIXELS 512   // The frame buffer pads every row of 480 pixels out to 512

// BMP pixels are stored blue, green, red
#define BMP_BLUE 0
#define BMP_GREEN 1
#define BMP_RED 2

static int screenshot_fd;

struct BitmapHeader {
    char id[2];
    uint32_t filesize;
    uint32_t reserved;
    uint32_t offset;
    uint32_t headsize;
    uint32_t width;
    uint32_t height;
    uint16_t planes;
    uint16_t bpp;
    uint32_t comp;
    uint32_t bitmapsize;
    uint32_t hres;
    uint32_t vres;
    uint32_t colors;
    uint32_t impcolors;
} __attribute__((packed));

static void bitmap_row_write(int file_offset) {
    sceIoLseek(screenshot_fd, file_offset, SEEK_SET);
    sceIoWrite(screenshot_fd, &file_buffer, BMP_ROW_BYTES);
}

// BMP files store the bottom row first, so each write_*_data walks the screen from the last row up.
static int write_8888_data(void *frame, int pixel_data_offset) {
    int file_offset = pixel_data_offset;
    uint8_t *pixels;
    uint8_t *out;
    int column;
    int row;

    for (row = BMP_HEIGHT - 1; row >= 0; row--) {
        pixels = frame + (row * FRAME_STRIDE_PIXELS * 4);
        for (column = 0; column < BMP_WIDTH; column++) {
            out = &file_buffer[column * BMP_BYTES_PER_PIXEL];
            out[BMP_RED] = pixels[column * 4];
            out[BMP_GREEN] = pixels[(column * 4) + 1];
            out[BMP_BLUE] = pixels[(column * 4) + 2];
        }
        bitmap_row_write(file_offset);
        file_offset += BMP_ROW_BYTES;
    }

    return 0;
}

static int write_5551_data(void *frame, int pixel_data_offset) {
    int file_offset = pixel_data_offset;
    uint16_t *pixels;
    uint8_t *out;
    int column;
    int row;

    for (row = BMP_HEIGHT - 1; row >= 0; row--) {
        pixels = frame;
        pixels += (row * FRAME_STRIDE_PIXELS);
        for (column = 0; column < BMP_WIDTH; column++) {
            out = &file_buffer[column * BMP_BYTES_PER_PIXEL];
            out[BMP_RED] = (pixels[column] & 0x1F) << 3;
            out[BMP_GREEN] = ((pixels[column] >> 5) & 0x1F) << 3;
            out[BMP_BLUE] = ((pixels[column] >> 10) & 0x1F) << 3;
        }
        bitmap_row_write(file_offset);
        file_offset += BMP_ROW_BYTES;
    }

    return 0;
}

static int write_565_data(void *frame, int pixel_data_offset) {
    int file_offset = pixel_data_offset;
    uint16_t *pixels;
    uint8_t *out;
    int column;
    int row;

    for (row = BMP_HEIGHT - 1; row >= 0; row--) {
        pixels = frame;
        pixels += (row * FRAME_STRIDE_PIXELS);
        for (column = 0; column < BMP_WIDTH; column++) {
            out = &file_buffer[column * BMP_BYTES_PER_PIXEL];
            out[BMP_RED] = (pixels[column] & 0x1F) << 3;
            out[BMP_GREEN] = ((pixels[column] >> 5) & 0x3F) << 2;
            out[BMP_BLUE] = ((pixels[column] >> 11) & 0x1F) << 3;
        }
        bitmap_row_write(file_offset);
        file_offset += BMP_ROW_BYTES;
    }

    return 0;
}

static int write_4444_data(void *frame, int pixel_data_offset) {
    int file_offset = pixel_data_offset;
    uint16_t *pixels;
    uint8_t *out;
    int column;
    int row;

    for (row = BMP_HEIGHT - 1; row >= 0; row--) {
        pixels = frame;
        pixels += (row * FRAME_STRIDE_PIXELS);
        for (column = 0; column < BMP_WIDTH; column++) {
            out = &file_buffer[column * BMP_BYTES_PER_PIXEL];
            out[BMP_RED] = (pixels[column] & 0xF) << 4;
            out[BMP_GREEN] = (pixels[column] & 0xF) << 4;
            out[BMP_BLUE] = (pixels[column] & 0xF) << 4;
        }
        bitmap_row_write(file_offset);
        file_offset += BMP_ROW_BYTES;
    }

    return 0;
}

int bitmap_write(void *frame_addr, void *ignored, int format, const char *file) {
    struct BitmapHeader bmp;
    int pixel_data = sizeof(struct BitmapHeader);

    memset(&bmp, 0, sizeof(struct BitmapHeader));
    memcpy(&bmp.id, BMP_ID, sizeof(bmp.id));
    bmp.filesize = BMP_WIDTH * BMP_HEIGHT * BMP_BYTES_PER_PIXEL + sizeof(struct BitmapHeader);
    bmp.offset = sizeof(struct BitmapHeader);
    bmp.headsize = 0x28;
    bmp.width = BMP_WIDTH;
    bmp.height = BMP_HEIGHT;
    bmp.planes = 1;
    bmp.bpp = 24;
    bmp.bitmapsize = BMP_WIDTH * BMP_HEIGHT * BMP_BYTES_PER_PIXEL;
    bmp.hres = BMP_PIXELS_PER_METER;
    bmp.vres = BMP_PIXELS_PER_METER;

    screenshot_fd = sceIoOpen(file, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (screenshot_fd < 0) {
        printf("Could not open file '%s' for writing\n", file);
        return -1;
    }

    sceIoWrite(screenshot_fd, &bmp, sizeof(struct BitmapHeader));

    switch (format) {
        case PSP_DISPLAY_PIXEL_FORMAT_565:
            write_565_data(frame_addr, pixel_data);
            break;
        case PSP_DISPLAY_PIXEL_FORMAT_5551:
            write_5551_data(frame_addr, pixel_data);
            break;
        case PSP_DISPLAY_PIXEL_FORMAT_4444:
            write_4444_data(frame_addr, pixel_data);
            break;
        case PSP_DISPLAY_PIXEL_FORMAT_8888:
            write_8888_data(frame_addr, pixel_data);
            break;
    };

    sceIoClose(screenshot_fd);

    return 0;
}

static int directory_exists(const char *path) {
    signed int fd = sceIoDopen(path);

    if (fd > 0) {
        sceIoDclose(fd);
        return 1;
    }
    return 0;
}

static void screenshot_choose_path(void) {
    if (directory_exists("ms0:/PICTURE/")) {
        strcpy(screen_path, "ms0:/PICTURE/screen%d.bmp");
    } else if (directory_exists("ms0:/PSP/PHOTO/")) {
        strcpy(screen_path, "ms0:/PSP/PHOTO/screen%d.bmp");
    } else if (!sceIoMkdir("ms0:/PICTURE", 0777)) {
        strcpy(screen_path, "ms0:/PICTURE/screen%d.bmp");
    } else {
        screen_path[0] = 0;
    }
}

static void screenshot_skip_taken_numbers(void) {
    signed int fd;

    while (1) {
        snprintf(buffer, sizeof(buffer), screen_path, screen_no);
        fd = sceIoOpen(buffer, PSP_O_RDONLY, 0777);
        if (fd > 0) {
            sceIoClose(fd);
            screen_no++;
        } else {
            break;
        }
    }
}

// Kernel addresses (0x8...) have their uncached mirror at 0xA..., user addresses at 0x4...
static void *frame_uncached_address(void *frame_addr) {
    u32 address = (u32) frame_addr;

    if (address & 0x80000000) {
        address |= 0xA0000000;
    } else {
        address |= UNCACHED;
    }
    return (void *) address;
}

void screenshot_path_init(void) {
    screenshot_choose_path();

    screen_no = 0;
    if (screen_path[0] != 0) {
        screenshot_skip_taken_numbers();
    }
}

void screenshot_handle_request(void) {
    void *frame_addr;
    int frame_width;
    int pixel_format;
    int sync = 1;

    if ((screen_time) && (screen_path[0])) {
        screen_time = 0;

        screenshot_skip_taken_numbers();

        if ((sceDisplayGetFrameBufferInternal(2, &frame_addr, &frame_width, &pixel_format, &sync) < 0) ||
            (frame_addr == NULL)) {
            return;
        }

        game_pause(thid);
        bitmap_write(frame_uncached_address(frame_addr), NULL, pixel_format, buffer);
        game_resume(thid);

        screen_no++;
    }
}
