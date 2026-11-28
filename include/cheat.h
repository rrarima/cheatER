#ifndef CHEATER_CHEAT_H
#define CHEATER_CHEAT_H

typedef struct Block {
    unsigned char flags;
    unsigned int address;
    unsigned int std_val; // Original (OFF) value
    unsigned int hak_val; // Cheat (ON) value
} Block;

// `len` blocks starting at index `block`
typedef struct Cheat {
    unsigned short block;
    unsigned short len;
    unsigned char flags;
    unsigned char name[32];
} Cheat;

// Block flags
#define FLAG_LINE_KIND (7 << 0)
#define FLAG_REAL (1 << 3) // The file gave this line a real address (0x08......), so save it back that way
#define FLAG_DMA (1 << 4)
#define FLAG_FREEZE (1 << 5)
#define FLAG_DWORD (3 << 6)
#define FLAG_UWORD (2 << 6)
#define FLAG_WORD (1 << 6)
#define FLAG_BYTE (0 << 6)

// The file format for these lines is in docs/03-code-formats.md
#define LINE_WRITE 0
#define LINE_JOKER 1
#define LINE_JOKER_NOT 2
#define LINE_END_IF 3
#define LINE_IF_EQUAL 4
#define LINE_IF_NOT_EQUAL 5
#define LINE_IF_LESS 6
#define LINE_IF_GREATER 7

#define JOKER_LINE_ADDRESS 0xFFFFFFFE
#define JOKER_NOT_LINE_ADDRESS 0xFFFFFFFD
#define END_IF_LINE_ADDRESS 0xFFFFFFFC

#define LINE_KIND(b) ((b)->flags & FLAG_LINE_KIND)
#define LINE_IS_IF(b) (LINE_KIND(b) >= LINE_IF_EQUAL)
#define LINE_HAS_NO_ADDRESS(b) (((b)->flags & FLAG_DMA) || ((LINE_KIND(b) != LINE_WRITE) && !LINE_IS_IF(b)))

// Cheat flags
#define FLAG_SELECTED (1 << 0)//If selected, will be disabled/enabled by music button
#define FLAG_CONSTANT (1 << 1)//If 1, cheat is constantly on regardless of music button
#define FLAG_FRESH (1 << 2)   //Cheat was just recently enabled/disabled
#define FLAG_MARKED_FOR_DELETE (1 << 3)

#define BLOCK_MAX 2048

// PSP memory map
#define USER_MEM_BASE 0x08800000                         // Start of user RAM; cheat file addresses are offsets from here
#define USER_MEM_START 0x08804000                        // First address a game uses (USER_MEM_BASE + 0x4000)
#define USER_MEM_END 0x0A000000                          // End of the 24MB of user RAM
#define UNCACHED 0x40000000                              // OR'd into an address to bypass the CPU cache
#define USER_MEM_UNCACHED (USER_MEM_BASE | UNCACHED)     // 0x48800000

#define START_ADDRESS 0x48804000 // USER_MEM_START | UNCACHED
#define END_ADDRESS 0x4A000000


// Where a cheat's pointer lines lead while its lines are walked (see cheat_ptr_line)
typedef struct CheatPtr {
    unsigned int ptr;     // Real address the last pointer line gave (0 = no pointer)
    unsigned char chain;  // The line before was a pointer line, so the next pointer line goes one level deeper
    unsigned char bad;    // A pointer was 0 or outside game RAM, so skip value lines until the pointer is reset
    unsigned char moved;  // A pointer changed since it was last seen, so the OFF values must be read again
} CheatPtr;

extern unsigned int block_total;
extern unsigned int cheat_total;
extern Block block[BLOCK_MAX];
extern Cheat cheat[BLOCK_MAX];
extern unsigned char cheat_status; // Cheats currently ON (music button)
extern unsigned char cheat_saved;  // OFF values have been captured
extern unsigned int cheat_hz;      // Re-apply delay in microseconds (0 = off)
extern unsigned char cheat_flash;  // Extra re-applies still to do
extern unsigned char cheat_real_default; // New cheats use real addresses (Settings)
extern unsigned int cheat_no;      // Counter used to name "NEW CHEAT %d"

unsigned int char2hex(unsigned char *data, unsigned int *type);
// `address` is cheat format. These return 0 when there's no room left.
int cheat_new(unsigned char size, unsigned int address, unsigned int value);
int cheat_add_line_to_last_cheat(unsigned char size, unsigned int address, unsigned int value);
unsigned int block_add(int fd, unsigned char *data);
unsigned int cheat_line_file_address(const Block *b);
int cheat_is_active(unsigned int cheat_index);
int cheat_reapply_conditional_cheats(void);
unsigned int cheat_remove_marked_from_list(void);
void cheat_toggle(unsigned int cheat_index, unsigned char enable);
void cheat_enable(unsigned int cheat_index);
void cheat_disable(unsigned int cheat_index);
void cheat_apply(unsigned char type);//0=Enable/Disable FLAG_FRESH, -1=Enable only all (Freeze on all)
void cheat_reload(void);

// Is `real` an address inside the game's RAM? Works with or without the uncached bit.
int cheat_ram_valid(unsigned int real);
// Read a word of game RAM (fd < 0) or of a RAM dump file (fd >= 0) at a real address.
unsigned int cheat_read_word(int fd, unsigned int real);
// Walking a cheat's lines: start, then call cheat_ptr_line on pointer lines and
// cheat_line_address on value lines. cheat_line_address returns 0 when the line can't be written.
void cheat_ptr_start(CheatPtr *p);
void cheat_ptr_line(CheatPtr *p, Block *b, int fd);
unsigned int cheat_line_address(CheatPtr *p, Block *b);
// Add a pointer cheat (real addresses): pointer at `base`, one chained pointer line per `chain`
// entry, then a 32-bit `value` written `last` bytes past the final pointer. Returns 1 if it fit.
int cheat_new_pointer(const char *name, unsigned int base, const unsigned int *chain, unsigned int chain_len,
                      unsigned int last, unsigned int value);

#endif // CHEATER_CHEAT_H
