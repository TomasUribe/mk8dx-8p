#pragma once
#include <stdbool.h>
#include "draw.h"
#include "files.h"
#include "update.h"

typedef enum { UP_IDLE, UP_CHECKING, UP_NEWEST, UP_FOUND, UP_LOADING, UP_DONE, UP_OFFLINE, UP_FAILED } UpState;

typedef struct {
    ModState state;
    char version[32];
    int error;         /* errno of a failed switch, 0 = none */
    bool game_open;    /* the game runs behind the app */
    float on;          /* 0..1: how far the switch and the picture have moved */
    float press;       /* 0..1: the switch is held */
    int fps;           /* the 60 fps setting: 1, 0, -1 = no settings file */
    float fps_on;      /* 0..1: how far its switch has moved */
    UpState up;
    char next[32];     /* the newer version */
    int percent;       /* of its download */
    UpdResult why;     /* of UP_FAILED */
    double time;       /* seconds, for the moving picture */
} Ui;

typedef struct { float x, y, w, h; } Area;
extern const Area UiSwitch, UiFps, UiAction, UiFpsAction, UiUpdate, UiExit;   /* what a finger can touch */

bool ui_can_switch(const Ui* u);
bool ui_can_fps(const Ui* u);
bool ui_can_update(const Ui* u);
void ui_still(Canvas* c, const Ui* u);    /* everything that only changes with the state */
void ui_moving(Canvas* c, const Ui* u);   /* the switch and the TV picture; paints over its own last frame */
