/* Updating the mod and this app from the project's GitHub releases. Plain C (jansson, zlib), no libnx and no network: tests/app_test.c runs it on the PC. net.h fetches. */
#pragma once
#include <stddef.h>

#define UPD_LIST "https://api.github.com/repos/TomasUribe/mk8dx-8p/releases?per_page=20"
#define UPD_FROM "https://github.com/TomasUribe/mk8dx-8p/releases/download/"
#define UPD_ZIP_LIMIT (16u << 20)
#define UPD_LIST_LIMIT (4u << 20)

typedef struct { char version[32], url[256], sha256[65]; size_t size; } Release;

/* as semantic versions: 0.13.0-beta.9 < 0.13.0-beta.10 < 0.13.0; "" is older than all */
int upd_compare(const char* a, const char* b);

/* the newest release above `installed` in GitHub's list. Betas only for who has a beta (`channel`: the version that says so). 1 = found, 0 = nothing newer, -1 = not a list */
int upd_pick(const char* json, size_t n, const char* installed, const char* channel, Release* out);

typedef enum { UPD_OK, UPD_DAMAGED, UPD_MANUAL /* it holds files this app doesn't know where to put */, UPD_FOREIGN /* another mod is installed */, UPD_CARD /* see errno */ } UpdResult;

/* Checks the zip (size, checksum, the version inside) and lays all its files out in mk8dx-8p/update on the card. Nothing of the installed mod is touched.
 * app: this app's own path below root. */
UpdResult upd_stage(const char* root, const void* zip, size_t n, const Release* r, const char* app);
/* Puts laid-out files in their places; also at every start, for an update that was cut off (power). 1 = an update went in, 0 = there was none, -1 = the card refused (errno), try again later */
int upd_apply(const char* root);

/* The settings file after an update: the player's own, plus what is new in the release's file, minus what it dropped. before: the release file they had (NULL = unknown). malloc'd */
char* upd_config(const char* user, const char* before, const char* now);

void sha256_hex(const void* data, size_t n, char out[65]);
