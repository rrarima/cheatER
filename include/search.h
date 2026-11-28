#ifndef CHEATER_SEARCH_H
#define CHEATER_SEARCH_H

/*
 * Memory search state and engine (src/search.c). The menu handlers and drawing live in the menu files.
 */

#include "cheat.h"

// Results shown on screen at once (a page of the results file)
#define SEARCH_WINDOW 100

// Search modes. 0-5 are the "unknown value" comparisons; 6 is exact "Equal to".
#define SEARCH_MODE_EXACT 6

// Return codes from search_step()
#define SEARCH_OK 0
#define SEARCH_ABORTED 1     // Held () - the hits found so far are kept
#define SEARCH_ERR_OPEN 2    // A file could not be opened or read
#define SEARCH_ERR_SPACE 3   // A file could not be written (Memory Stick full)

extern unsigned char cheat_search;
extern unsigned char search_mode;
extern unsigned int search_no;
extern unsigned int search_max;
extern unsigned int search_history_counter;
extern Block search_history[16];
extern unsigned int search_result_counter;   // Total results in the current step
extern unsigned int search_window_start;     // Index of the first result in search_address[]
extern unsigned int search_window_count;     // How many results are in search_address[] (<= SEARCH_WINDOW)
extern unsigned int search_address[SEARCH_WINDOW];
extern unsigned char *search_mode_name[];

// Clear the search history and default every entry to 32-bit.
void search_history_reset(void);

// Shift the history down one row and store the mode of the step just made.
void search_history_push(unsigned char std_val);

// Run one step. `mode` is SEARCH_MODE_EXACT for exact searches or search_mode for unknown-value ones.
// `flags` gives the value width (FLAG_BYTE/FLAG_WORD/FLAG_DWORD). `unknown` uses the RAM dump on the first step.
// Returns a SEARCH_* code.
int search_step(unsigned int mode, unsigned int flags, unsigned int target, unsigned char unknown);

// Load the page of results starting at `start` from the current step's file into search_address[].
void search_window_load(unsigned int start);

#endif // CHEATER_SEARCH_H
