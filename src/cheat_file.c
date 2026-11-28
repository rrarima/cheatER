#include <pspiofilemgr.h>
#include <pspkernel.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "cheat_file.h"
#include "common.h"
#include "file_buffer.h"


unsigned char game_dir[] = "ms0:/seplugins/cheatER/__________.txt";
unsigned char game_id[11];

#define LOAD_YIELD_BYTES 256
#define TEMP_FILE_PATH "ms0:/seplugins/cheatER/temp.txt"

enum {
    SAVE_LINE_START,
    SAVE_COPY_COMMENT,
    SAVE_SKIP_REST_OF_LINE
};

// One '!' after '#' selects the cheat for the music button, a second '!' makes it constant.
static void cheat_mark_default_on(Cheat *c) {
    if (c->flags & FLAG_SELECTED) {
        c->flags |= FLAG_CONSTANT;
        c->flags &= ~FLAG_SELECTED;
    } else {
        c->flags |= FLAG_SELECTED;
    }
}

void cheat_load(void) {
    signed int fd;

    fd = sceIoOpen(game_dir, PSP_O_RDONLY, 0777);
    if (fd > 0) {
        unsigned int file_size = sceIoLseek(fd, 0, SEEK_END);
        sceIoLseek(fd, 0, SEEK_SET);
        unsigned int file_offset = 0;
        unsigned char comment_mode = 0;
        unsigned char name_mode = 0;
        unsigned int bytes_since_yield = 0;

        while (file_offset < file_size) {
            if (++bytes_since_yield >= LOAD_YIELD_BYTES) {
                bytes_since_yield = 0;
                sceKernelDelayThread(1500);
            }
            sceIoRead(fd, &buffer[0], 1);

            if ((buffer[0] == '\r') || (buffer[0] == '\n')) {
                comment_mode = 0;
                if (name_mode) {
                    cheat_total++;
                    name_mode = 0;
                }
            } else if ((buffer[0] == ' ') && (!name_mode)) {
            } else if (buffer[0] == ';') {
                comment_mode = 1;
                if (name_mode) {
                    cheat_total++;
                    name_mode = 0;
                }
            } else if (buffer[0] == '#') {
                if (cheat_total >= BLOCK_MAX) { break; }
                cheat[cheat_total].block = block_total;
                cheat[cheat_total].flags = 0;
                cheat[cheat_total].len = 0;
                cheat[cheat_total].name[0] = 0;
                name_mode = 1;
            } else if ((buffer[0] == '!') && (name_mode)) {
                cheat_mark_default_on(&cheat[cheat_total]);
            } else if ((!comment_mode) && (name_mode)) {
                if (name_mode < sizeof(cheat[cheat_total].name)) {
                    cheat[cheat_total].name[name_mode - 1] = buffer[0];
                    name_mode++;
                    cheat[cheat_total].name[name_mode - 1] = 0;
                }
            } else if ((!comment_mode) && (!name_mode)) {
                int out_of_block_space = !block_add(fd, buffer);
                if (out_of_block_space) {
                    if (cheat_total != 0) {
                        cheat_total--;
                        break;
                    }
                }
                if (cheat_total != 0) {
                    cheat[cheat_total - 1].len++;
                }
            }

            file_offset = sceIoLseek(fd, 0, SEEK_CUR);
        }
        sceIoClose(fd);
    }
    cheats_in_file = cheat_total;
}

unsigned int cheats_in_file = 0;

static void write_cheat_header(int fd, Cheat *c) {
    if (c->flags & FLAG_CONSTANT) {
        sceIoWrite(fd, "#!!", 3);
    } else if (c->flags & FLAG_SELECTED) {
        sceIoWrite(fd, "#!", 2);
    } else {
        sceIoWrite(fd, "#", 1);
    }
    sceIoWrite(fd, &c->name, strlen(c->name));
    sceIoWrite(fd, "\r\n", 2);
}

static void write_block_address(int fd, Block *b) {
    snprintf(buffer, sizeof(buffer), "0x%08lX ", cheat_line_file_address(b));
    sceIoWrite(fd, buffer, strlen(buffer));
}

static void format_frozen_value(Block *b) {
    switch (b->flags & FLAG_DWORD) {
        case FLAG_DWORD:
            snprintf(buffer, sizeof(buffer), "0x________\r\n");
            break;

        case FLAG_WORD:
            snprintf(buffer, sizeof(buffer), "0x____\r\n");
            break;

        case FLAG_BYTE:
            snprintf(buffer, sizeof(buffer), "0x__\r\n");
            break;
    }
}

static void format_cheat_value(Block *b) {
    switch (b->flags & FLAG_DWORD) {
        case FLAG_DWORD:
            snprintf(buffer, sizeof(buffer), "0x%08lX\r\n", b->hak_val);
            break;

        case FLAG_WORD:
            snprintf(buffer, sizeof(buffer), "0x%04hX\r\n", (unsigned short) b->hak_val);
            break;

        case FLAG_BYTE:
            snprintf(buffer, sizeof(buffer), "0x%02hX\r\n", (unsigned char) b->hak_val);
            break;
    }
}

static void replace_cheat_file_with_temp(void) {
    sceIoRemove(game_dir);
    sceIoRename(TEMP_FILE_PATH, game_dir);
}

void cheat_save() {
    unsigned char file_char = 0;
    unsigned char file_misc[3];
    unsigned int file_size = 0;
    unsigned int cheat_index = -1;
    unsigned int block_index = 0;
    unsigned char file_mode = SAVE_LINE_START;
    int fd;
    int temp_fd;

    fd = sceIoOpen(game_dir, PSP_O_RDONLY, 0777);
    if (fd > 0) {
        file_size = sceIoLseek(fd, 0, SEEK_END);
        sceIoLseek(fd, 0, SEEK_SET);

        file_buffer_offset = 1024;
        file_buffer_file_offset = 0;

        temp_fd = sceIoOpen(TEMP_FILE_PATH, PSP_O_WRONLY | PSP_O_CREAT, 0777);
        if (temp_fd <= 0) {
            sceIoClose(fd);
            return;
        }

        while (file_buffer_file_offset < file_size) {
            FILE_BUFFER_READ(&file_char, 1);
            if (file_buffer_size == 0) break;

            if (file_mode == SAVE_LINE_START) {
                switch (file_char) {
                    case ';':
                        file_mode = SAVE_COPY_COMMENT;
                        sceIoWrite(temp_fd, ";", 1);
                        break;

                    case '#':
                        file_mode = SAVE_SKIP_REST_OF_LINE;
                        cheat_index++;
                        if (cheat_index != 0) {
                            sceIoWrite(temp_fd, "\r\n", 2);
                        }

                        if (cheat_index >= cheat_total) {
                            sceIoClose(temp_fd);
                            sceIoClose(fd);
                            return;
                        }

                        block_index = cheat[cheat_index].block;

                        write_cheat_header(temp_fd, &cheat[cheat_index]);
                        break;

                    case '0':
                        if ((file_buffer_file_offset) < file_size) {
                            FILE_BUFFER_PEEK(file_misc[0], 0);
                            if (file_misc[0] == 'x') {
                                if (cheat_index == (unsigned int) -1) {
                                    sceIoClose(temp_fd);
                                    sceIoClose(fd);
                                    return;
                                }
                                if (block_index >= (cheat[cheat_index].block + cheat[cheat_index].len)) {
                                    sceIoClose(temp_fd);
                                    sceIoClose(fd);
                                    return;
                                }

                                write_block_address(temp_fd, &block[block_index]);

                                if (block[block_index].flags & FLAG_FREEZE) {
                                    format_frozen_value(&block[block_index]);
                                } else {
                                    format_cheat_value(&block[block_index]);
                                }
                                sceIoWrite(temp_fd, buffer, strlen(buffer));

                                file_mode = SAVE_SKIP_REST_OF_LINE;
                                block_index++;
                            }
                        }
                        break;
                }
            } else if (file_mode == SAVE_COPY_COMMENT) {
                if ((file_char == '\r') || (file_char == '\n')) {
                    sceIoWrite(temp_fd, "\r\n", 2);
                    file_mode = SAVE_LINE_START;
                } else {
                    sceIoWrite(temp_fd, &file_char, 1);
                }
            } else if (file_mode == SAVE_SKIP_REST_OF_LINE) {
                if ((file_char == '\r') || (file_char == '\n')) {
                    file_mode = SAVE_LINE_START;
                }
            }
        }

        sceIoClose(temp_fd);
        sceIoClose(fd);

        replace_cheat_file_with_temp();
    }

    fd = sceIoOpen(game_dir, PSP_O_CREAT | PSP_O_WRONLY | PSP_O_APPEND, 0777);
    if (fd > 0) {
        cheat_index++;
        if (cheat_index != 0) sceIoWrite(fd, "\r\n", 2);
        while (cheat_index < cheat_total) {
            write_cheat_header(fd, &cheat[cheat_index]);

            block_index = cheat[cheat_index].block;
            while (block_index < (cheat[cheat_index].block + cheat[cheat_index].len)) {
                write_block_address(fd, &block[block_index]);

                format_cheat_value(&block[block_index]);
                sceIoWrite(fd, buffer, strlen(buffer));

                block_index++;
            }

            cheat_index++;
            sceIoWrite(fd, "\r\n", 2);
        }

        sceIoClose(fd);
        cheats_in_file = cheat_total;
    }
}

#define CHEAT_LINE_MAX 512

// Read one line, including its '\n', into `line`. Returns the length, 0 at end of file, or -1 if it can't be read or doesn't fit.
static int cheat_read_line(int fd, char *line, unsigned int max) {
    unsigned int length = 0;
    char c;

    while (1) {
        int got = sceIoRead(fd, &c, 1);
        if (got < 0) return -1;
        if (got == 0) return length;
        if (length >= max) return -1;

        line[length++] = c;
        if (c == '\n') return length;
    }
}

// Same rule as cheat_load: the first non-space character decides what the line is.
static char cheat_line_kind(const char *line, unsigned int length) {
    unsigned int first = 0;
    while ((first < length) && (line[first] == ' ')) first++;
    return (first < length) ? line[first] : '\n';
}

static int is_marked_cheat_in_file(unsigned int index) {
    return (index < cheats_in_file) && (cheat[index].flags & FLAG_MARKED_FOR_DELETE);
}

// The file is only replaced once the new copy is complete
static int rewrite_cheat_file_without_marked_cheats(void) {
    char line[CHEAT_LINE_MAX];
    unsigned int name_lines_seen = 0;
    unsigned char inside_deleted_cheat = 0;
    unsigned char failed = 0;
    int length;
    int fd;
    int temp_fd;

    fd = sceIoOpen(game_dir, PSP_O_RDONLY, 0777);
    if (fd <= 0) return 0;

    temp_fd = sceIoOpen(TEMP_FILE_PATH, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (temp_fd <= 0) {
        sceIoClose(fd);
        return 0;
    }

    while (1) {
        length = cheat_read_line(fd, line, sizeof(line));
        if (length < 0) {
            failed = 1;
            break;
        }
        if (length == 0) break;

        char kind = cheat_line_kind(line, length);

        if (kind == '#') {
            inside_deleted_cheat = is_marked_cheat_in_file(name_lines_seen);
            name_lines_seen++;
        } else if (kind == ';') {
            inside_deleted_cheat = 0;
        }

        if (!inside_deleted_cheat) {
            if (sceIoWrite(temp_fd, line, length) != length) {
                failed = 1;
                break;
            }
        }
    }

    sceIoClose(temp_fd);
    sceIoClose(fd);

    if (failed) {
        sceIoRemove(TEMP_FILE_PATH);
        return 0;
    }

    replace_cheat_file_with_temp();
    return 1;
}

int cheat_delete_marked(void) {
    unsigned int counter;
    unsigned int marked_in_file = 0;

    for (counter = 0; counter < cheat_total; counter++) {
        if (is_marked_cheat_in_file(counter)) marked_in_file++;
    }

    if (marked_in_file) {
        if (!rewrite_cheat_file_without_marked_cheats()) return CHEAT_FILE_NOT_REWRITTEN;
        cheats_in_file -= marked_in_file;
    }
    return (int) cheat_remove_marked_from_list();
}

void cheat_reload(void) {
    unsigned int counter = 0;
    if (cheat_saved) {
        while (counter < cheat_total) {
            cheat_disable(counter);
            counter++;
        }
    }

    cheat_status = 0;
    cheat_flash = 0;
    cheat_saved = 0;
    cheat_total = 0;
    block_total = 0;

    cheat_load();
}
