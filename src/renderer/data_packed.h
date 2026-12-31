/* data_packed.h - one of the game's data tables out of Data\data.ssa: The Art of Conquest has no loose Data\db files. */
#ifndef EEP_DATA_PACKED_H
#define EEP_DATA_PACKED_H
#include <windows.h>
/* db\<name> of <game folder>\Data\data.ssa, unpacked, for the caller to free(); NULL: not there */
BYTE *data_packed(const char *game, const char *name, long *size);
#endif
