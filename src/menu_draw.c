#include <pspdebug.h>
#include <psppower.h>
#include <pspsysmem.h>
#include <pspthreadman.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cheat.h"
#include "cheat_file.h"
#include "common.h"
#include "float_format.h"
#include "menu.h"
#include "menu_draw.h"
#include "menu_style.h"

#define ASCII_COLUMN_WIDTH 4

static void menu_draw_screen(void);


static unsigned char printable_or_dot(unsigned char character) {
    return ((character <= 0x20) || (character == 0xFF)) ? '.' : character;
}

static void menu_draw_ascii_column(unsigned int address, unsigned int length) {
    unsigned int index;
    for (index = 0; index < ASCII_COLUMN_WIDTH; index++) {
        buffer[index] = (index < length) ? printable_or_dot(*((unsigned char *) (address + index))) : '.';
    }
    buffer[ASCII_COLUMN_WIDTH] = 0;
    pspDebugScreenPuts(buffer);
}

static void menu_draw_float_column(unsigned int address) {
    pspDebugScreenPuts("         ");
    f_cvt(address, buffer, sizeof(buffer), 6, MODE_GENERIC);
    pspDebugScreenPuts(buffer);
}

void menu_set_row_colour(int selected) {
    pspDebugScreenSetTextColor(selected ? COLOR_ROW_CURSOR : COLOR_GREY);
}

int menu_row_hidden(int row, int selected, int half, int total) {
    int rows_past_end = (selected + half) - total;
    int rows_before_start = half - selected;
    int first_visible = (selected - half) - (rows_past_end > 0 ? rows_past_end : 0);
    int last_visible = (selected + half) + (rows_before_start > 0 ? rows_before_start : 0);
    return (row < first_visible) || (row > last_visible);
}

void menu_draw_value_columns(unsigned int *value, unsigned char flags, unsigned char indent) {
    switch (flags & FLAG_DWORD) {
        case FLAG_DWORD:
            snprintf(buffer, sizeof(buffer), "%s0x%08lX  ", indent ? "  " : "", *value);
            break;
        case FLAG_WORD:
            snprintf(buffer, sizeof(buffer), "%s0x____%04hX  ", indent ? "  " : "", (unsigned short) *value);
            break;
        case FLAG_BYTE:
            snprintf(buffer, sizeof(buffer), "%s0x______%02hX  ", indent ? "  " : "", (unsigned char) *value);
            break;
    }
    pspDebugScreenPuts(buffer);

    switch (flags & FLAG_DWORD) {
        case FLAG_DWORD:
            snprintf(buffer, sizeof(buffer), "%010u  ", *value);
            break;
        case FLAG_WORD:
            snprintf(buffer, sizeof(buffer), "%010u  ", (unsigned short) *value);
            break;
        case FLAG_BYTE:
            snprintf(buffer, sizeof(buffer), "%010u  ", (unsigned char) *value);
            break;
    }
    pspDebugScreenPuts(buffer);

    menu_draw_ascii_column((unsigned int) value, ASCII_COLUMN_WIDTH);
    menu_draw_float_column((unsigned int) value);
}

void menu_draw_memory_columns(unsigned int address, unsigned char flags) {
    unsigned int ascii_length = 2;

    //Read through the cache: an uncached read can show an old value the game has not written back yet
    address &= ~UNCACHED;

    switch (flags & FLAG_DWORD) {
        case FLAG_DWORD:
            snprintf(buffer, sizeof(buffer), "0x%08lX  ", *((unsigned int *) (address)));
            break;
        case FLAG_WORD:
            snprintf(buffer, sizeof(buffer), "0x____%04hX  ", *((unsigned short *) (address)));
            break;
        case FLAG_BYTE:
            snprintf(buffer, sizeof(buffer), "0x______%02hX  ", *((unsigned char *) (address)));
            break;
    }
    pspDebugScreenPuts(buffer);

    switch (flags & FLAG_DWORD) {
        case FLAG_DWORD:
            snprintf(buffer, sizeof(buffer), "%010lu  ", *((unsigned int *) (address)));
            break;
        case FLAG_WORD:
            snprintf(buffer, sizeof(buffer), "%010lu  ", *((unsigned short *) (address)));
            break;
        case FLAG_BYTE:
            snprintf(buffer, sizeof(buffer), "%010lu  ", *((unsigned char *) (address)));
            break;
    }
    pspDebugScreenPuts(buffer);

    if ((flags & FLAG_DWORD) == FLAG_BYTE) ascii_length = 1;
    if ((flags & FLAG_DWORD) == FLAG_DWORD) ascii_length = ASCII_COLUMN_WIDTH;
    menu_draw_ascii_column(address, ascii_length);
    menu_draw_float_column(address);
}

// Battery percent. Reading it asks the power chip, which is slow next to drawing,
// and every key press redraws the menu, so keep the last reading for 5 seconds.
static int menu_battery_percent(void) {
    const unsigned int battery_reading_max_age_us = 5000000;
    static int percent = -1;
    static unsigned int read_at = 0;
    unsigned int now = sceKernelGetSystemTimeLow();
    if ((percent < 0) || ((now - read_at) > battery_reading_max_age_us)) {
        percent = scePowerGetBatteryLifePercent();
        read_at = now;
    }
    return percent;
}

void menu_draw_header(void) {
    pspDebugScreenSetXY(49, 0);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    snprintf(buffer, sizeof(buffer), "Game ID: %s", game_id);
    pspDebugScreenPuts(buffer);

    pspDebugScreenSetXY(49, 1);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    snprintf(buffer, sizeof(buffer), "Battery: ");
    pspDebugScreenPuts(buffer);
    pspDebugScreenSetTextColor(0x0000FF00);
    snprintf(buffer, sizeof(buffer), "%02d%%", menu_battery_percent());
    pspDebugScreenPuts(buffer);

    pspDebugScreenSetXY(0, 0);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("cheatER");
    pspDebugScreenSetXY(0, 1);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("The NitePR Revamp\n\n");

    pspDebugScreenSetTextColor(COLOR_YELLOW);
    pspDebugScreenSetTextColor(cheat_status ? COLOR_GREEN : COLOR_RED);
    pspDebugScreenPuts(
            cheat_status ? "[CHEATS ARE ON]\n\n" : (!cheat_saved ? "[ALL CHEATS ARE OFF]\n\n" : "[CHEATS ARE OFF]\n\n"));
}

void menu_draw_welcome(void) {
    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("[Welcome!]");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("\n--------------------------------------------------------------------");
    pspDebugScreenSetTextColor(COLOR_RED);
    pspDebugScreenPuts(
            "Please tell CheatER when to generate OFF codes by pressing\nthe MUSICAL NOTE button while inside the game at least once\nand NOT when the cheat menu is showing!!!\n\n");
    pspDebugScreenSetTextColor(COLOR_GREEN);
    pspDebugScreenPuts(
            "HINTs:\n - To take a screenshot, press DOWN + SQUARE\n\n - Some cheats need the Settings->Cheat Hz option to be set to 15/1000\n   This is for cheats that overwrite a changing value\n\n");
    pspDebugScreenSetXY(0, 26);
    pspDebugScreenSetTextColor(COLOR_YELLOW);
    pspDebugScreenPuts("                        Press [START] to Continue");
    pspDebugScreenSetTextColor(COLOR_WHITE);
}

void menu_draw_tab_bar(void) {
    //The order here must match enum MenuTab in menu.h
    pspDebugScreenSetTextColor(tab_selected == TAB_CHEATS ? COLOR_WHITE : COLOR_GREY);
    pspDebugScreenPuts("[Cheats] ");
    pspDebugScreenSetTextColor(tab_selected == TAB_SEARCHER ? COLOR_WHITE : COLOR_GREY);
    pspDebugScreenPuts("[Searcher] ");
    pspDebugScreenSetTextColor(tab_selected == TAB_MEM_VIEW ? COLOR_WHITE : COLOR_GREY);
    pspDebugScreenPuts("[Mem View] ");
    pspDebugScreenSetTextColor(tab_selected == TAB_DECODER ? COLOR_WHITE : COLOR_GREY);
    pspDebugScreenPuts("[Decoder] ");
    pspDebugScreenSetTextColor(tab_selected == TAB_TOOLS ? COLOR_WHITE : COLOR_GREY);
    pspDebugScreenPuts("[Tools] ");
    pspDebugScreenSetTextColor(tab_selected == TAB_WATCH ? COLOR_WHITE : COLOR_GREY);
    pspDebugScreenPuts("[Watch] ");
    pspDebugScreenSetTextColor(tab_selected == TAB_SETTINGS ? COLOR_WHITE : COLOR_GREY);
    pspDebugScreenPuts("[Settings]");
    pspDebugScreenSetTextColor(COLOR_GREY);
    pspDebugScreenPuts("\n--------------------------------------------------------------------");
}

#define COPY_BOX_X 25
#define COPY_BOX_Y 15
#define COPY_BOX_INSIDE 16
#define FONT_BOX_LEFT_EDGE 0xC9
#define FONT_BOX_RIGHT_EDGE 0xC6
#define FONT_BOX_LINE 0xC3

static void copy_box_edge(unsigned char c) {
    pspDebugScreenSetBackColor(COLOR_BLACK);
    pspDebugScreenSetTextColor(COLOR_SKY_BLUE);
    snprintf(buffer, sizeof(buffer), "%c", c);
    pspDebugScreenPuts(buffer);
}

static void copy_box_line(unsigned int y, unsigned char left, unsigned char fill, unsigned char right,
                          unsigned int back) {
    unsigned int i;
    pspDebugScreenSetXY(COPY_BOX_X, y);
    copy_box_edge(left);
    pspDebugScreenSetBackColor(back);
    for (i = 0; i < COPY_BOX_INSIDE; i++) buffer[i] = fill;
    buffer[COPY_BOX_INSIDE] = 0;
    pspDebugScreenPuts(buffer);
    copy_box_edge(right);
}

static void copy_box_option(unsigned int y, unsigned int choice, const char *text) {
    pspDebugScreenSetXY(COPY_BOX_X, y);
    copy_box_edge(FONT_BOX_LEFT_EDGE);
    pspDebugScreenPuts(" ");
    pspDebugScreenSetTextColor((copy_menu == choice) ? COLOR_RED : COLOR_SKY_BLUE);
    pspDebugScreenPuts((copy_menu == choice) ? ">" : " ");
    pspDebugScreenSetTextColor(COLOR_SKY_BLUE);
    pspDebugScreenPuts(text);
    copy_box_edge(FONT_BOX_RIGHT_EDGE);
}

void menu_draw_copy_menu(void) {
    copy_box_line(COPY_BOX_Y, FONT_BOX_LEFT_EDGE, FONT_BOX_LINE, FONT_BOX_RIGHT_EDGE, COLOR_BLUE);
    pspDebugScreenSetXY(COPY_BOX_X, COPY_BOX_Y + 1);
    copy_box_edge(FONT_BOX_LEFT_EDGE);
    pspDebugScreenSetBackColor(COLOR_BLUE);
    pspDebugScreenSetTextColor(COLOR_WHITE);
    pspDebugScreenPuts("   - Copier -   ");
    copy_box_edge(FONT_BOX_RIGHT_EDGE);
    copy_box_line(COPY_BOX_Y + 2, FONT_BOX_LEFT_EDGE, ' ', FONT_BOX_RIGHT_EDGE, COLOR_BLUE);
    copy_box_line(COPY_BOX_Y + 3, FONT_BOX_LEFT_EDGE, FONT_BOX_LINE, FONT_BOX_RIGHT_EDGE, COLOR_BLACK);
    copy_box_option(COPY_BOX_Y + 4, COPY_CHOICE_COPY, "Copy Address  ");
    copy_box_option(COPY_BOX_Y + 5, COPY_CHOICE_PASTE, "Paste Address ");
    copy_box_option(COPY_BOX_Y + 6, COPY_CHOICE_WATCH, "Watch Address ");
    copy_box_line(COPY_BOX_Y + 7, FONT_BOX_LEFT_EDGE, ' ', FONT_BOX_RIGHT_EDGE, COLOR_BLACK);
    copy_box_line(COPY_BOX_Y + 8, ' ', FONT_BOX_LINE, ' ', COLOR_BLACK);
    pspDebugScreenSetBackColor(COLOR_BLACK);
    pspDebugScreenSetTextColor(COLOR_SKY_BLUE);
}

// The menu is drawn off-screen and then copied to the screen in one go, so it never shows
// a half-drawn or blank frame. Same format as the screen: 16-bit 565, 512 pixels per line.

#define MENU_FRAME_BYTES (512 * 272 * 2)

static SceUID menu_back_block = -1;
static void *menu_back_buffer = NULL;

// If there's no room, menu_back_buffer stays NULL and the menu draws straight onto the screen instead.
void menu_back_buffer_open(void) {
    if (menu_back_buffer) return;

    menu_back_block = sceKernelAllocPartitionMemory(1, "cheatERmenu", PSP_SMEM_Low, MENU_FRAME_BYTES, NULL);
    if (menu_back_block >= 0) menu_back_buffer = sceKernelGetBlockHeadAddr(menu_back_block);
}

void menu_back_buffer_close(void) {
    if (menu_back_block >= 0) sceKernelFreePartitionMemory(menu_back_block);
    menu_back_block = -1;
    menu_back_buffer = NULL;
}

// Points text output back at the screen for anything printed outside menu_draw() (search progress, error messages).
void menu_present(void) {
    if (!menu_back_buffer) return;

    memcpy(vram, menu_back_buffer, MENU_FRAME_BYTES);
    pspDebugScreenSetBase((u32 *) vram);
}

// With the back buffer this isn't needed (menu_draw() always starts from a clear buffer), and skipping it avoids a blank flash.
void menu_clear_screen(void) {
    if (!menu_back_buffer) pspDebugScreenInitEx(vram, 0, 0);
}

void menu_draw(void) {
    if (menu_back_buffer) pspDebugScreenInitEx(menu_back_buffer, 0, 0);
    menu_draw_screen();
    menu_present();
}

static void menu_draw_screen(void) {
    menu_draw_header();

    if (lol_init) {
        menu_draw_welcome();
        return;
    }

    if (ext_menu) {
        switch (ext_menu) {
            case EXT_EDIT_CHEAT:
                menu_draw_edit_cheat();
                break;
            case EXT_SEARCH:
                menu_draw_edit_search();
                break;
            case EXT_DIFF_SEARCH:
                menu_draw_edit_diff_search();
                break;
            case EXT_TEXT_SEARCH:
                menu_draw_edit_text_search();
                break;
        }
    } else {
        menu_draw_tab_bar();

        switch (tab_selected) {
            case TAB_CHEATS:
                menu_draw_cheats_tab();
                break;
            case TAB_SEARCHER:
                menu_draw_searcher_tab();
                break;
            case TAB_MEM_VIEW:
                menu_draw_browser_tab();
                break;
            case TAB_DECODER:
                menu_draw_decoder_tab();
                break;
            case TAB_TOOLS:
                menu_draw_tools_tab();
                break;
            case TAB_WATCH:
                menu_draw_watch_tab();
                break;
            case TAB_SETTINGS:
                menu_draw_settings_tab();
                break;
        }
    }

    if (copy_menu) menu_draw_copy_menu();
}
