// Unknown "name=value" lines are skipped, so older and newer cheatER versions can share the file

#include <pspiofilemgr.h>
#include <stdio.h>
#include <string.h>

#include "cheat.h"
#include "menu.h"
#include "settings.h"

#define SETTINGS_PATH "ms0:/seplugins/cheatER/settings.txt"
#define SETTINGS_FILE_MAX 512

typedef struct Settings {
    unsigned int pause;
    unsigned int browse_lines;
    unsigned int browse_real;
    unsigned int decode_real;
    unsigned int real_new;
    unsigned int cheat_hz;
} Settings;

static Settings settings_on_disk;

static void settings_copy_from_menu(Settings *s) {
    s->pause = cheat_pause;
    s->browse_lines = browse_lines;
    s->browse_real = (browse_format == UNCACHED);
    s->decode_real = (decode_format == UNCACHED);
    s->real_new = cheat_real_default;
    s->cheat_hz = cheat_hz;
}

static void settings_apply_to_menu(const Settings *s) {
    cheat_pause = s->pause ? 1 : 0;
    browse_lines = (s->browse_lines == 8) ? 8 : 16;
    browse_format = s->browse_real ? UNCACHED : USER_MEM_UNCACHED;
    decode_format = s->decode_real ? UNCACHED : USER_MEM_UNCACHED;
    cheat_real_default = s->real_new ? 1 : 0;
    cheat_hz = s->cheat_hz;
}

static unsigned int read_decimal(const char *s) {
    unsigned int n = 0;
    while ((*s >= '0') && (*s <= '9')) n = (n * 10) + (unsigned int) (*s++ - '0');
    return n;
}

static void settings_read_line(Settings *s, const char *line) {
    const char *eq = strchr(line, '=');
    unsigned int key_length;
    unsigned int value;

    if (eq == NULL) return;
    key_length = (unsigned int) (eq - line);
    value = read_decimal(eq + 1);

#define SETTING(name, field) \
    if ((key_length == sizeof(name) - 1) && (strncmp(line, name, key_length) == 0)) s->field = value;
    SETTING("pause", pause)
    SETTING("browse_lines", browse_lines)
    SETTING("browse_real", browse_real)
    SETTING("decode_real", decode_real)
    SETTING("real_new", real_new)
    SETTING("cheat_hz", cheat_hz)
#undef SETTING
}

void settings_load(void) {
    char text[SETTINGS_FILE_MAX + 1];
    char *line;
    int length;
    int fd;

    settings_copy_from_menu(&settings_on_disk);

    fd = sceIoOpen(SETTINGS_PATH, PSP_O_RDONLY, 0777);
    if (fd < 0) return;
    length = sceIoRead(fd, text, SETTINGS_FILE_MAX);
    sceIoClose(fd);
    if (length <= 0) return;
    text[length] = 0;

    line = text;
    while (*line) {
        char *end = line;
        while (*end && (*end != '\r') && (*end != '\n')) end++;
        if (*end) *end++ = 0;
        settings_read_line(&settings_on_disk, line);
        line = end;
    }
    settings_apply_to_menu(&settings_on_disk);
}

void settings_save_if_changed(void) {
    char text[SETTINGS_FILE_MAX];
    Settings now;
    int fd;
    int length;

    settings_copy_from_menu(&now);
    if (memcmp(&now, &settings_on_disk, sizeof(now)) == 0) return;

    length = snprintf(text, sizeof(text),
                      "pause=%u\r\nbrowse_lines=%u\r\nbrowse_real=%u\r\ndecode_real=%u\r\nreal_new=%u\r\ncheat_hz=%u\r\n",
                      now.pause, now.browse_lines, now.browse_real, now.decode_real, now.real_new, now.cheat_hz);

    fd = sceIoOpen(SETTINGS_PATH, PSP_O_WRONLY | PSP_O_CREAT | PSP_O_TRUNC, 0777);
    if (fd < 0) return;
    if (sceIoWrite(fd, text, length) == length) settings_on_disk = now;
    sceIoClose(fd);
}
