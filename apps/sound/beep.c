/*
 * beep - sound the ICON speaker. Replaces ELKS's beep, which drives PC
 * timer hardware the ICON doesn't have, and takes its options too.
 *
 *   beep                         800 Hz for 1/8 second
 *   beep -f 440 -l 500           440 Hz for 500 ms
 *   beep -f 1000 -r 3 -d 100     three beeps, 100 ms apart
 *   beep -f1059 -l300 -n -f1188 -l500     ELKS style: -n starts the next beep
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <signal.h>
#include "icon-sound.h"

static void stop(int sig)
{
    nosound();
    exit(1);
}

static void usage(void)
{
    fputs("usage: beep [-f Hz] [-l ms] [-r repeats] [-d ms between] [-n next beep ...]\n", stderr);
    exit(1);
}

int main(int argc, char **argv)
{
    unsigned hz = 800, len = 125, delay = 100, reps = 1, n;
    int i = 1;

    sound_open();
    signal(SIGINT, stop);
    signal(SIGTERM, stop);
    for (;;) {
        int next = 0;
        for (; i < argc && !next; i++) {
            char *a = argv[i], *v;
            if (a[0] != '-' || !a[1] || !strchr("flrdn", a[1]))
                usage();
            if (a[1] == 'n') {
                next = 1;
                continue;
            }
            if (a[2])
                v = a + 2;              /* -f440 */
            else if (i + 1 < argc)
                v = argv[++i];          /* -f 440 */
            else
                usage();
            switch (a[1]) {
            case 'f': hz = (unsigned) atoi(v); break;
            case 'l': len = (unsigned) atoi(v); break;
            case 'r': reps = (unsigned) atoi(v); break;
            case 'd': delay = (unsigned) atoi(v); break;
            }
        }
        for (n = 0; n < reps; n++) {
            if (n)
                usleep((unsigned long) delay * 1000UL);
            beep(hz, len);
        }
        if (!next)
            break;
        reps = 1;
    }
    return 0;
}
