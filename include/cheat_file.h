#ifndef CHEATER_CHEAT_FILE_H
#define CHEATER_CHEAT_FILE_H

// ms0:/seplugins/cheatER/<GAME ID>.txt. The 10 underscores are replaced with the game ID at boot.
extern unsigned char game_dir[];
extern unsigned char game_id[11]; // 10-character ID from UMD_DATA.BIN, zero-terminated

// The first cheats_in_file cheats in memory are the .txt's cheats, in file order. Cheats added in
// the menu come after them and aren't in the file until Save cheats.
extern unsigned int cheats_in_file;

void cheat_load(void);
void cheat_save(void);

#define CHEAT_FILE_NOT_REWRITTEN (-1)
int cheat_delete_marked(void); // How many were deleted, or CHEAT_FILE_NOT_REWRITTEN (then none are)

enum CwcheatImportResult {
    CWCHEAT_NO_DATABASE,
    CWCHEAT_GAME_NOT_IN_DATABASE,
    CWCHEAT_IMPORTED
};
enum CwcheatImportResult cwcheat_import(unsigned int *added, unsigned int *skipped);

#endif // CHEATER_CHEAT_FILE_H
