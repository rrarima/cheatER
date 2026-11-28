// Runs on a PC (tests/host/run.sh), not the PSP. Includes the .c files so it can reach their static functions.
#include "psp_stub.h"

#include <stdio.h>
#include <string.h>

#include "cheat.h"

unsigned int block_total, cheat_total;
Block block[BLOCK_MAX];
Cheat cheat[BLOCK_MAX];
unsigned char cheat_saved = 0;
unsigned char cheat_pause = 0;
unsigned char game_id[11] = "ULUS-10041";
unsigned char game_dir[] = "ms0:/seplugins/cheatER/ULUS-10041.txt";
unsigned char buffer[64];
SceCtrlData pad;

void cheat_ptr_start(CheatPtr *p) {}
void cheat_ptr_line(CheatPtr *p, Block *b, int fd) {}
unsigned int cheat_line_address(CheatPtr *p, Block *b) { return 0; }

static const char *fake_cheat_db;
static size_t fake_cheat_db_read;
static unsigned char fake_kernel_memory[0x4000];

int sceIoOpen(const char *path, int flags, int mode) {
    fake_cheat_db_read = 0;
    return 3;
}

int sceIoRead(int fd, void *data, unsigned int size) {
    size_t left = strlen(fake_cheat_db) - fake_cheat_db_read;
    if (size > left) size = (unsigned int) left;
    memcpy(data, fake_cheat_db + fake_cheat_db_read, size);
    fake_cheat_db_read += size;
    return (int) size;
}

int sceIoWrite(int fd, const void *data, unsigned int size) { return (int) size; }
int sceIoLseek(int fd, long offset, int whence) { return 0; }
int sceIoClose(int fd) { return 0; }
int sceIoRemove(const char *path) { return 0; }
SceUID sceKernelAllocPartitionMemory(int p, const char *n, int t, unsigned int s, void *a) { return 1; }
void *sceKernelGetBlockHeadAddr(SceUID id) { return fake_kernel_memory; }
int sceKernelFreePartitionMemory(SceUID id) { return 0; }
int sceKernelDelayThread(unsigned int us) { return 0; }
void sceKernelDcacheWritebackInvalidateAll(void) {}
int sceCtrlPeekBufferPositive(SceCtrlData *data, int count) { return 0; }
int scePowerGetCpuClockFrequencyInt(void) { return 333; }
int scePowerGetBusClockFrequencyInt(void) { return 166; }
int scePowerSetClockFrequency(int cpu, int ram, int bus) { return 0; }
void pspDebugScreenSetXY(int x, int y) {}
void pspDebugScreenPuts(const char *text) {}
void pspDebugScreenSetTextColor(unsigned int colour) {}

#include "cwcheat.c"
#include "search.c"

static int failures = 0;
#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            printf("  FAIL %s:%d  %s\n", __func__, __LINE__, #condition);    \
            failures++;                                                      \
        }                                                                    \
    } while (0)

static unsigned int bits_of(float f) {
    unsigned int bits;
    memcpy(&bits, &f, 4);
    return bits;
}

static int float_search_finds(unsigned int mode, float in_ram, unsigned int typed, unsigned int range_end) {
    put_range_ends_in_order_as_sort_keys(mode, &typed, &range_end);
    return search_match(mode, 4, 0, bits_of(in_ram), typed, range_end);
}

static int int_search_finds(unsigned int mode, unsigned int width, unsigned int last_step, unsigned int in_ram,
                            unsigned int typed, unsigned int range_end) {
    put_range_ends_in_order_as_sort_keys(mode, &typed, &range_end);
    return search_match(mode, width, last_step, in_ram, typed, range_end);
}

static const char *ULUS_10041_CHEAT_DB =
        "_S ULUS-00001\n_C0 Other game\n_L 0x20000010 0x00000001\n"
        "_S ULUS10041\r\n_G Test\r\n"
        "_C0 Ammo\r\n_L 0x2016ADC0 0x000003E7\r\n"
        "_C1 Moon jump\r\n_L 0xD0000000 0x10004000\r\n_L 0x1016EEBC 0x00004080\r\n_L 0x00100000 0x00000005\r\n"
        "_C0 Pointer\r\n_L 0x601A5BA0 0x00000F0F\r\n_L 0x00020001 0x0000056C\r\n"
        "_C0 Multi test\r\n_L 0xE0020005 0x10123456\r\n_L 0x00100000 0x00000001\r\n"
        "_L 0x00100001 0x00000002\r\n_L 0x00100002 0x00000003\r\n"
        "_C0 Copy bytes\r\n_L 0x50000000 0x00000010\r\n_L 0x00000100 0x00000000\r\n"
        "_C0 Ammo\r\n_L 0x2016ADC0 0x00000001\r\n"
        "_S ULUS-99999\n_C0 Next game\n_L 0x20000010 0x00000001\n";

static unsigned int imported;
static unsigned int skipped;

static enum CwcheatImportResult import_cheat_db(const char *db) {
    cheat_total = 0;
    block_total = 0;
    fake_cheat_db = db;
    return cwcheat_import(&imported, &skipped);
}

static Block *lines_of_cheat(unsigned int index) {
    return &block[cheat[index].block];
}

/* ---- Search ---- */

static void float_rounds_to_100_finds_99_point_7_but_not_101(void) {
    CHECK(float_search_finds(SEARCH_MODE_FLOAT_ROUNDS_TO, 100.0f, 100, 0));
    CHECK(float_search_finds(SEARCH_MODE_FLOAT_ROUNDS_TO, 99.7f, 100, 0));
    CHECK(!float_search_finds(SEARCH_MODE_FLOAT_ROUNDS_TO, 101.0f, 100, 0));
    CHECK(!float_search_finds(SEARCH_MODE_FLOAT_ROUNDS_TO, -100.0f, 100, 0));
}

static void float_rounds_to_minus_5_finds_minus_5_point_2_but_not_5(void) {
    CHECK(float_search_finds(SEARCH_MODE_FLOAT_ROUNDS_TO, -5.2f, (unsigned int) -5, 0));
    CHECK(!float_search_finds(SEARCH_MODE_FLOAT_ROUNDS_TO, 5.0f, (unsigned int) -5, 0));
}

static void float_between_works_across_zero_with_the_ends_either_way_round(void) {
    CHECK(float_search_finds(SEARCH_MODE_FLOAT_BETWEEN, 0.0f, (unsigned int) -10, 10));
    CHECK(float_search_finds(SEARCH_MODE_FLOAT_BETWEEN, -9.5f, 10, (unsigned int) -10));
    CHECK(!float_search_finds(SEARCH_MODE_FLOAT_BETWEEN, 10.5f, (unsigned int) -10, 10));
}

static void float_search_never_finds_nan(void) {
    CHECK(!float_search_finds(SEARCH_MODE_FLOAT_BETWEEN, 0.0f / 0.0f, (unsigned int) -1000000, 1000000));
}

static void float_went_up_and_down_counts_negative_floats_right(void) {
    CHECK(search_match(SEARCH_MODE_FLOAT_GREATER, 4, bits_of(-2.0f), bits_of(-1.0f), 0, 0));
    CHECK(!search_match(SEARCH_MODE_FLOAT_GREATER, 4, bits_of(1.0f), bits_of(-1.0f), 0, 0));
    CHECK(search_match(SEARCH_MODE_FLOAT_LESS, 4, bits_of(0.5f), bits_of(-3.0f), 0, 0));
}

static void between_200_and_100_finds_150_but_not_201(void) {
    CHECK(int_search_finds(SEARCH_MODE_BETWEEN, 2, 0, 150, 200, 100));
    CHECK(!int_search_finds(SEARCH_MODE_BETWEEN, 2, 0, 201, 200, 100));
}

static void signed_went_up_sees_minus_1_to_1_as_going_up(void) {
    CHECK(int_search_finds(SEARCH_MODE_GREATER_SIGNED, 1, 0xFF, 0x01, 0, 0));
    CHECK(!int_search_finds(SEARCH_MODE_GREATER, 1, 0xFF, 0x01, 0, 0));
    CHECK(int_search_finds(SEARCH_MODE_LESS_SIGNED, 2, 0x0001, 0xFFFE, 0, 0));
}

static void moved_by_at_least_10_finds_moves_both_ways(void) {
    CHECK(int_search_finds(SEARCH_MODE_CHANGED_BY_AT_LEAST, 4, 100, 85, 10, 0));
    CHECK(int_search_finds(SEARCH_MODE_CHANGED_BY_AT_LEAST, 1, 5, (unsigned char) -5, 10, 0));
    CHECK(!int_search_finds(SEARCH_MODE_CHANGED_BY_AT_LEAST, 4, 100, 95, 10, 0));
}

static void the_old_search_modes_still_work(void) {
    CHECK(int_search_finds(SEARCH_MODE_INC_BY, 1, 0xFF, 0x01, 2, 0));
    CHECK(int_search_finds(SEARCH_MODE_EXACT, 2, 0, 0x1234, 0x51234, 0));
}

static void marking_a_result_twice_counts_it_once(void) {
    search_marks_clear();
    CHECK(search_mark_result(5, 1));
    CHECK(search_mark_result(5, 1));
    CHECK(search_result_is_marked(5));
    CHECK(search_mark_count == 1);
}

static void unmarking_a_result_takes_it_off_the_count(void) {
    search_marks_clear();
    search_mark_result(5, 1);
    CHECK(search_mark_result(5, 0));
    CHECK(!search_result_is_marked(5));
    CHECK(search_mark_count == 0);
}

static void results_past_2048_cant_be_marked(void) {
    search_marks_clear();
    CHECK(!search_mark_result(SEARCH_MARK_MAX, 1));
    CHECK(search_mark_count == 0);
}

/* ---- CWCheat import ---- */

static void import_adds_only_this_games_codes_it_can_run(void) {
    CHECK(import_cheat_db(ULUS_10041_CHEAT_DB) == CWCHEAT_IMPORTED);
    CHECK(imported == 4);
    CHECK(cheat_total == 4);
}

static void import_skips_copy_bytes_and_a_second_code_with_the_same_name(void) {
    import_cheat_db(ULUS_10041_CHEAT_DB);
    CHECK(skipped == 2);
}

static void imported_32bit_write_keeps_its_cheat_format_address(void) {
    import_cheat_db(ULUS_10041_CHEAT_DB);
    CHECK(cheat[0].len == 1);
    CHECK(block[0].address == 0x0896ADC0);
    CHECK(block[0].hak_val == 0x3E7);
    CHECK((block[0].flags & FLAG_DWORD) == FLAG_DWORD);
    CHECK(!(block[0].flags & FLAG_REAL));
}

static void imported_joker_only_covers_its_line_then_ends(void) {
    Block *lines;

    import_cheat_db(ULUS_10041_CHEAT_DB);
    lines = lines_of_cheat(1);
    CHECK(cheat[1].flags == FLAG_SELECTED);
    CHECK(cheat[1].len == 4);
    CHECK(LINE_KIND(&lines[0]) == LINE_JOKER);
    CHECK(lines[0].address == JOKER_LINE_ADDRESS);
    CHECK(lines[0].hak_val == 0x4000);
    CHECK(LINE_KIND(&lines[1]) == LINE_WRITE);
    CHECK((lines[1].flags & FLAG_DWORD) == FLAG_WORD);
    CHECK(LINE_KIND(&lines[2]) == LINE_END_IF);
    CHECK(LINE_KIND(&lines[3]) == LINE_WRITE);
    CHECK((lines[3].flags & FLAG_DWORD) == FLAG_BYTE);
}

static void imported_pointer_writes_at_its_offset_then_ends_the_pointer(void) {
    Block *lines;

    import_cheat_db(ULUS_10041_CHEAT_DB);
    lines = lines_of_cheat(2);
    CHECK(cheat[2].len == 3);
    CHECK(lines[0].flags & FLAG_DMA);
    CHECK(lines[0].hak_val == 0x001A5BA0);
    CHECK(lines[1].address == 0x0880056C);
    CHECK(lines[1].hak_val == 0x0F0F);
    CHECK(lines[2].flags & FLAG_DMA);
    CHECK(lines[2].hak_val == 0xFFFFFFFF);
}

static void imported_multi_line_test_ends_after_the_lines_it_covers(void) {
    Block *lines;

    import_cheat_db(ULUS_10041_CHEAT_DB);
    lines = lines_of_cheat(3);
    CHECK(cheat[3].len == 5);
    CHECK(LINE_KIND(&lines[0]) == LINE_IF_NOT_EQUAL);
    CHECK(lines[0].address == 0x08923456);
    CHECK(lines[0].hak_val == 5);
    CHECK((lines[0].flags & FLAG_DWORD) == FLAG_WORD);
    CHECK(LINE_KIND(&lines[3]) == LINE_END_IF);
    CHECK(lines[4].hak_val == 3);
}

static void import_says_when_the_game_isnt_in_the_database(void) {
    CHECK(import_cheat_db("_S ULES-00000\n_C0 X\n_L 0x20000000 0x1\n") == CWCHEAT_GAME_NOT_IN_DATABASE);
    CHECK(imported == 0);
}

int main(void) {
    float_rounds_to_100_finds_99_point_7_but_not_101();
    float_rounds_to_minus_5_finds_minus_5_point_2_but_not_5();
    float_between_works_across_zero_with_the_ends_either_way_round();
    float_search_never_finds_nan();
    float_went_up_and_down_counts_negative_floats_right();
    between_200_and_100_finds_150_but_not_201();
    signed_went_up_sees_minus_1_to_1_as_going_up();
    moved_by_at_least_10_finds_moves_both_ways();
    the_old_search_modes_still_work();
    marking_a_result_twice_counts_it_once();
    unmarking_a_result_takes_it_off_the_count();
    results_past_2048_cant_be_marked();

    import_adds_only_this_games_codes_it_can_run();
    import_skips_copy_bytes_and_a_second_code_with_the_same_name();
    imported_32bit_write_keeps_its_cheat_format_address();
    imported_joker_only_covers_its_line_then_ends();
    imported_pointer_writes_at_its_offset_then_ends_the_pointer();
    imported_multi_line_test_ends_after_the_lines_it_covers();
    import_says_when_the_game_isnt_in_the_database();

    printf(failures ? "%d FAILED\n" : "All passed\n", failures);
    return failures != 0;
}
