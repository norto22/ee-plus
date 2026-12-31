/* campaign_file.h - what a campaign's file (Data\Campaigns\*.ssa) tells: its missions in their order and its painting.
   The file may be cut off or damaged: every length in it is checked before it is used. */
#ifndef EEPLUS_CAMPAIGN_FILE_H
#define EEPLUS_CAMPAIGN_FILE_H
#include <windows.h>

#define CAMPAIGN_MISSIONS 32
typedef struct {
    int missions;                                         /* 0: the file cannot be read */
    char mission[CAMPAIGN_MISSIONS][64];
    DWORD painting, painting_size;                        /* a JPEG in the file; size 0: none */
} Campaign;

int campaign_read(const char *path, Campaign *out);       /* 1: it can be played */
BYTE *campaign_painting(const char *path, const Campaign *c, DWORD *size);        /* the JPEG; the caller frees it */
#endif
