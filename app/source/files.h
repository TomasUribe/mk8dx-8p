/* The mod's two files on the SD card, and switching them on and off by renaming. Plain C, no libnx: tests/app_test.c runs it on the PC. */
#pragma once
#include <stddef.h>

#define MOD_EXEFS "atmosphere/contents/0100152000022000/exefs"

typedef enum {
    MOD_ON,         /* subsdk9 (ours) and main.npdm are in place */
    MOD_OFF,        /* both carry the ending .off, which Atmosphere does not load */
    MOD_MISSING,    /* neither */
    MOD_FOREIGN,    /* the active files belong to another mod: never touched */
    MOD_INCOMPLETE, /* one of the two files is gone */
} ModState;

/* root ends in '/'. version (may be NULL) gets the mod's version, "" when unknown */
ModState mod_state(const char* root, char* version, size_t len);

/* does this file's read-only data say "mk8dx-8p <number>"? 1 = ours, 0 = not ours, -1 = can't read it */
int mod_file_version(const char* path, char* version, size_t len);
int file_move(const char* from, const char* to);   /* over an older file of that name; 0 or an errno */

/* 0 = done; otherwise an errno, and the files are as they were */
int mod_set(const char* root, int on);

/* the word redraw60 (every view redrawn in every frame) in the mod's settings, read as the mod reads them: 1 = on, 0 = off, -1 = no settings file */
#define MOD_CONFIG "mk8dx-8p/config.txt"
int fps60_get(const char* root);
int fps60_set(const char* root, int on);   /* 0 = done, or an errno; everything else in the file stays as it is */
