/*
 * tts-host.c - run the ICON's text-to-speech on a PC, for testing and for
 * building the exception dictionary.
 *
 *   tts-host -p < words        print "word<TAB>phones" for each word (rules and dictionary)
 *   tts-host -o out.lpc TEXT   write the chip bitstream for TEXT
 *
 * cc -DTTS_HOST -DTTS_DIPHONES='"out/diphones.dat"' -DTTS_DICT='"out/tts.dic"' -o tts-host tts-host.c
 */
#include "tts.h"

int main(int argc, char **argv)
{
    char line[256], ph[512];

    if (argc > 1 && !strcmp(argv[1], "-p")) {
        if (tts_open() < 0)
            return 1;
        while (fgets(line, sizeof line, stdin)) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0])
                printf("%s\t%s\n", line, tts_phones(line, ph, sizeof ph));
        }
        return 0;
    }
    if (argc > 3 && !strcmp(argv[1], "-o")) {
        tts_out = fopen(argv[2], "wb");
        return tts_say(argv[3]) < 0;
    }
    fprintf(stderr, "usage: tts-host -p < words | tts-host -o OUT TEXT\n");
    return 2;
}
