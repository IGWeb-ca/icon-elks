/*
 * tune - play a tune on the ICON speaker. (Not called play: ELKS has its own
 * play, for /dev/dsp sound cards.)
 *
 *   tune                      a demo (Beethoven's Ode to Joy)
 *   tune [-t bpm] 'C4 D E F G/2 R/4 G'
 *
 * Each note is a letter A-G (R = rest), then optionally # or b, an octave
 * digit (4 = middle C; it carries on to later notes), and /N for its
 * length: /1 whole, /2 half, /4 quarter (the default, also carried on),
 * /8 eighth. A trailing . makes a note half as long again. Tempo is in
 * quarter notes per minute (default 120).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <signal.h>
#include "icon-sound.h"

static void stop(int sig)
{
    nosound();
    exit(1);
}

static const char demo[] =
    "E4 E F G G F E D C C D E E. D/8 D/2 "
    "E/4 E F G G F E D C C D E D. C/8 C/2";

int main(int argc, char **argv)
{
    const char *p = demo;
    int octave = 4, len = 4, bpm = 120, i;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-t") && i + 1 < argc)
            bpm = atoi(argv[++i]);
        else if (argv[i][0] != '-')
            p = argv[i];
        else {
            fputs("usage: tune [-t bpm] ['C4 D E/8 F# G/2 R ...']\n", stderr);
            return 1;
        }
    }
    if (bpm < 20)
        bpm = 20;
    sound_open();
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    while (*p) {
        char name[3];
        unsigned long ms;
        unsigned hz;
        int dotted = 0;

        while (*p == ' ' || *p == '\t' || *p == ',')
            p++;
        if (!*p)
            break;
        name[0] = toupper(*p++);
        name[1] = name[2] = 0;
        if (*p == '#' || *p == 'b')
            name[1] = *p++;
        if (isdigit(*p))
            octave = *p++ - '0';
        if (*p == '/') {
            p++;
            len = atoi(p);
            while (isdigit(*p))
                p++;
            if (len < 1)
                len = 4;
        }
        if (*p == '.') {
            dotted = 1;
            p++;
        }
        ms = 240000UL / ((unsigned long) bpm * len);   /* 4 quarters to a whole */
        if (dotted)
            ms += ms / 2;
        hz = name[0] == 'R' ? 0 : note_hz(name, octave);
        if (hz) {
            /* a short gap keeps repeated notes apart */
            tone(hz);
            usleep((ms - ms / 8) * 1000UL);
            nosound();
            usleep((ms / 8) * 1000UL);
        } else
            usleep(ms * 1000UL);
    }
    nosound();
    return 0;
}
