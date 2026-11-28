#ifndef CHEATER_SEARCH_H
#define CHEATER_SEARCH_H

#include "cheat.h"

// Results shown on screen at once (a page of the results file)
#define SEARCH_WINDOW 100

enum SearchMode {
    SEARCH_MODE_SAME = 0,
    SEARCH_MODE_DIFFERENT,
    SEARCH_MODE_GREATER,
    SEARCH_MODE_LESS,
    SEARCH_MODE_INC_BY,
    SEARCH_MODE_DEC_BY,
    SEARCH_MODE_EXACT,
    SEARCH_MODE_BETWEEN,
    SEARCH_MODE_GREATER_SIGNED,
    SEARCH_MODE_LESS_SIGNED,
    SEARCH_MODE_CHANGED_BY_AT_LEAST,
    SEARCH_MODE_FLOAT_ROUNDS_TO,
    SEARCH_MODE_FLOAT_BETWEEN,
    SEARCH_MODE_FLOAT_GREATER,
    SEARCH_MODE_FLOAT_LESS,
    SEARCH_MODE_COUNT
};

// Return codes from search_step()
#define SEARCH_OK 0
#define SEARCH_ABORTED 1     // Held () - the hits found so far are kept
#define SEARCH_ERR_OPEN 2    // A file could not be opened or read
#define SEARCH_ERR_SPACE 3   // A file could not be written (Memory Stick full)
#define SEARCH_ERR_FLOAT_NEEDS_32BIT 4

#define SEARCH_MARK_MAX BLOCK_MAX

extern unsigned char cheat_search;
extern unsigned char search_mode;
extern unsigned char search_exact_mode;
extern unsigned char search_showing_range_end_b;
extern unsigned int search_no;
extern unsigned int search_max;
extern unsigned int search_history_counter;
// [0] is the value being typed, with a range's other end kept in std_val.
// [1..] are the steps run, newest first, with the mode in std_val.
extern Block search_history[16];
extern unsigned int search_result_counter;   // Total results in the current step
extern unsigned int search_window_start;     // Index of the first result in search_address[]
extern unsigned int search_window_count;     // How many results are in search_address[] (<= SEARCH_WINDOW)
extern unsigned int search_address[SEARCH_WINDOW];
extern unsigned char *search_mode_name[];

int search_mode_uses_typed_value(unsigned int mode);
int search_mode_is_range(unsigned int mode);
int search_mode_is_float(unsigned int mode);
int search_mode_compares_with_last_step(unsigned int mode);

// Clear the search history and default every entry to 32-bit.
void search_history_reset(void);
// Shift the history down one row and store the mode of the step just made.
void search_history_push(unsigned char std_val);
// Run one step. `flags` gives the value width (FLAG_BYTE/FLAG_WORD/FLAG_DWORD). `unknown` uses the
// RAM dump on the first step. Returns a SEARCH_* code.
int search_step(unsigned int mode, unsigned int flags, unsigned int typed, unsigned int range_end,
                unsigned char unknown);
// Load the page of results starting at `start` from the current step's file into search_address[].
void search_window_load(unsigned int start);

int search_result_is_marked(unsigned int index);
int search_mark_result(unsigned int index, int marked); // 0 if `index` is past SEARCH_MARK_MAX
void search_marks_clear(void);
extern unsigned int search_mark_count;
extern unsigned int search_mark_run_start;

#endif // CHEATER_SEARCH_H
