#pragma once

#include <common.hpp>

/*
 * Feature flags from sd:/mk8dx-8p/config.txt: whole tokens separated by spaces,
 * commas or newlines; '#' starts a comment. A missing file means the defaults and
 * is written out with them so it can be edited.
 */
namespace mk8p::config {
    constexpr const char* Path = "sd:/mk8dx-8p/config.txt";

    struct Flags {
        bool unlock = false;   /* skip the "Switch 2 only" dialog for 5-8 players */
        bool split4 = false;   /* give 5-8 players the 4-way split setup the game uses for 3-4 */
        bool trace = false;    /* log menu events, page transitions, controller applet calls */
    };

    const Flags& Get();
    /* Reads the file (SD must be mounted). Returns false if the file was missing (defaults used). */
    bool Load();
}
