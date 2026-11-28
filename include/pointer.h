#ifndef CHEATER_POINTER_H
#define CHEATER_POINTER_H

/*
 * Pointer Finder (Tools tab). Heap memory moves between runs, so instead of the value's address
 * we look for a pointer to it that sits in a loaded game module (static memory never moves).
 * Scan for words in RAM holding target - offset, list static pointers first, re-check after a
 * level change to drop the ones that stopped leading to the value, and go deeper when the
 * pointer is itself on the heap. All addresses are real cached addresses (0x08......).
 */

#define PTR_SCORE_HEAP 0x80000000 // Score bit for a pointer stored outside the game modules
#define PTR_MAX 128       // Pointers kept from one scan (the best ones)
#define PTR_DEPTH 4       // Most pointer levels

typedef struct PtrCandidate {
    unsigned int at;      // Address the pointer is stored at
    unsigned int offset;  // What to add to the pointer to reach the target
    unsigned int score;   // Lower is better: static first, then small offset
} PtrCandidate;

// Rows of the Tools tab; the pointers found are listed after TOOLS_ROWS
enum ToolsRow {
    TOOLS_ROW_ADDRESS = 0,
    TOOLS_ROW_MAX_OFFSET,
    TOOLS_ROW_SCAN,
    TOOLS_ROW_RECHECK,
    TOOLS_ROW_ADD_ORIGIN_CHEAT,
    TOOLS_ROW_FIND_WRITERS,
    TOOLS_ROW_RESET,
    TOOLS_ROWS
};

enum ToolsList {
    TOOLS_LIST_POINTERS = 0,
    TOOLS_LIST_WRITERS
};
extern unsigned char tools_list;

extern PtrCandidate ptr_list[PTR_MAX];
extern unsigned int ptr_count;      // Pointers in ptr_list
extern unsigned int ptr_found;      // Pointers the last scan saw (can be more than PTR_MAX)
extern unsigned int ptr_origin;     // The address you found (health, ammo...)
extern unsigned int ptr_target;     // What this level looks for (ptr_origin at level 0)
extern unsigned int ptr_range;      // Biggest offset to accept
extern unsigned int ptr_depth;      // Levels gone deeper
extern unsigned int ptr_chain[PTR_DEPTH]; // Offsets of the levels above, ptr_chain[0] is nearest the value
extern unsigned char ptr_scanned;   // A scan has run at this level
extern char ptr_status[64];         // Last result message, shown above the helper line

// Read the address ranges of the loaded game modules. Call when the menu opens.
void pointer_regions_refresh(void);
// Is `real` inside a loaded game module (so it never moves)?
int pointer_is_static(unsigned int real);
// Returns 0 once `index` is past the last game module
int pointer_module_code(unsigned int index, unsigned int *code_start, unsigned int *code_end, unsigned int *gp);

// Scan RAM for pointers to ptr_target. Returns 1, or 0 if the player held () to abort.
int pointer_scan(void);
// Keep only the pointers whose whole chain still leads to ptr_origin.
void pointer_recheck(void);
// Make candidate `index` the next level's target (its pointer address) and scan for it.
int pointer_deeper(unsigned int index);
// Follow candidate `index` through its chain. Returns the address it leads to now, or 0.
unsigned int pointer_resolve(unsigned int index);
// Add candidate `index` as a pointer cheat writing the current value at ptr_origin.
int pointer_add_cheat(unsigned int index);
// Clear the results and levels; ptr_target goes back to ptr_origin.
void pointer_reset(void);

#endif // CHEATER_POINTER_H
