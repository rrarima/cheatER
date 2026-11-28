#ifndef CHEATER_CHEAT_FILE_H
#define CHEATER_CHEAT_FILE_H

// ms0:/seplugins/cheatER/<GAME ID>.txt. The 10 underscores are replaced with the game ID at boot.
extern unsigned char game_dir[];
extern unsigned char game_id[11]; // 10-character ID from UMD_DATA.BIN, zero-terminated

void cheat_load(void);
void cheat_save(void);

// Remove cheat `index` from the cheat file. Returns 1 if the file was changed. Reload the cheats afterwards.
unsigned char cheat_delete(unsigned int index);

#endif // CHEATER_CHEAT_FILE_H
