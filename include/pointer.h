#ifndef CHEATER_POINTER_H
#define CHEATER_POINTER_H

/*
 * Pointer Finder (Tools tab). Finds where a value lives for good, so a code works every boot.
 *
 * 1. Static check: an address inside a loaded game module (its code, data or bss) never moves,
 *    so a plain code works. Anything else is heap memory the game made at run time.
 * 2. Pointer scan: find words in RAM that hold an address a little below the target
 *    (target - offset). Pointers stored in static memory are listed first.
 * 3. Re-check: after a level change, set the new address of the value. Only pointers that
 *    still lead to it are kept.
 * 4. Go deeper: a pointer that is itself on the heap can be scanned for in turn (multi-level).
 *
 * All addresses here are real cached addresses (0x08......).
 */

#define PTR_MAX 128       // Pointers kept from one scan (the best ones)
#define PTR_DEPTH 4       // Most pointer levels

typedef struct PtrCandidate {
    unsigned int at;      // Address the pointer is stored at
    unsigned int offset;  // What to add to the pointer to reach the target
    unsigned int score;   // Lower is better: static first, then small offset
} PtrCandidate;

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
