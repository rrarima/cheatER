#ifndef CHEATER_WATCH_H
#define CHEATER_WATCH_H

#define WATCH_MAX 16
#define WATCH_NAME_MAX 16
#define WATCH_LIST_FULL (-1)
#define WATCH_NOT_FOUND (-1)
#define WATCH_NOT_GAME_RAM (-2)

typedef struct WatchEntry {
    unsigned int cached_address;
    unsigned char width_flags;
    char name[WATCH_NAME_MAX + 1];
} WatchEntry;

extern WatchEntry watch_list[WATCH_MAX];
extern unsigned int watch_count;

// An address already watched gives back its index instead of being added again
int watch_add(unsigned int address, unsigned char width_flags);
void watch_remove(unsigned int index);
void watch_mark_unsaved(void);
int watch_find_in_range(unsigned int from, unsigned int up_to_not_including);

void watch_load_for_this_game(void);
void watch_save_if_changed(void);

#endif // CHEATER_WATCH_H
