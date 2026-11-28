#ifndef CHEATER_WRITERS_H
#define CHEATER_WRITERS_H

// The PSP has no debugger to catch a write as it happens, so this reads the game's code for store
// instructions instead. Only stores whose address the code just before them gives are certain.

#define WRITER_MAX 48

typedef struct Writer {
    unsigned int pc;
    unsigned char address_is_certain;
} Writer;

extern Writer writer_list[WRITER_MAX];
extern unsigned int writer_count;
extern unsigned int writer_found;

void writer_scan(unsigned int target, const unsigned int *struct_offsets, unsigned int offset_count);

#endif // CHEATER_WRITERS_H
