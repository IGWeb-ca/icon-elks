/*
 * say - speak through the ICON workstation's speech chip.
 *
 *   say hello there, how are you?   any English text (text-to-speech)
 *   say -                           read the text from standard input
 *   say -s cat                      spell it out letter by letter
 *   say -p word...                  show the phones each word is said with
 *   say -r hello                    use only the recorded phrases (no rules)
 *   say -f FILE.lpc                 a TMS5220 bitstream file (make-vocab.sh)
 *   say -o FILE.lpc TEXT...         save the speech for TEXT in a file, for -f
 *   say -l                          list the recorded phrases
 *
 * A word or phrase that has a recording of its own in /lib/speech.dat is
 * played from it, since a recording sounds best. Anything else is spoken by
 * text-to-speech (tts.h): rules and a dictionary turn the spelling into
 * speech sounds, which are joined from /lib/diphones.dat.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "icon-speech.h"
#include "tts.h"

static char text[1024];

static void spell(const char *w)
{
    char c[2];

    for (; *w; w++) {
        if (!isalnum(*w))
            continue;
        c[0] = tolower(*w);
        c[1] = 0;
        speak_word(c);
    }
}

static void list(void)
{
    int i, n = speech_count();

    if (n == 0) {
        fputs("say: no " SPEECH_LIB "\n", stderr);
        return;
    }
    for (i = 0; i < n; i++) {
        const char *w = speech_name(i);
        printf("%s ", w[0] == 'w' && w[1] == '_' ? w + 2 : w);
    }
    printf("\n");
}

/* A recording for this text? It must be one word: the phrase names have no spaces */
static int recorded(const char *s)
{
    char name[16];
    int n = 0;


    for (; *s && n < 13; s++) {
        if (isalnum(*s))
            name[n++] = tolower(*s);
        else if (!strchr(" .,!?", *s))
            return -1;
        else if (n && s[1] && isalnum(s[1]))
            return -1;                          /* more than one word */
    }
    if (n == 0 || n > 12)
        return -1;
    name[n] = 0;
    if (speak_word(name) == 0)
        return 0;
    if (n > 10)
        return -1;
    memmove(name + 2, name, n + 1);             /* the spelling game's words */
    name[0] = 'w';
    name[1] = '_';
    return speak_word(name);
}

static void speak(const char *s, int only_recorded)
{

    if (tts_outfd < 0 && recorded(s) == 0)
        return;
    if (only_recorded) {
        spell(s);
        return;
    }
    if (tts_say(s) < 0) {
        fputs("say: no " TTS_DIPHONES ": spelling it out\n", stderr);
        spell(s);
    }
}

int main(int argc, char **argv)
{
    int i, spell_out = 0, phones = 0, only_rec = 0;
    unsigned n = 0;

    if (argc < 2) {
        fputs("usage: say [-s|-p|-r|-o FILE] TEXT... | say - | say -f FILE.lpc | say -l\n", stderr);
        return 1;
    }
    if (!strcmp(argv[1], "-l")) {
        list();
        return 0;
    }
    for (i = 1; i < argc && argv[i][0] == '-' && argv[i][1]; i++) {
        if (!strcmp(argv[i], "-s"))
            spell_out = 1;
        else if (!strcmp(argv[i], "-p"))
            phones = 1;
        else if (!strcmp(argv[i], "-r"))
            only_rec = 1;
        else if (!strcmp(argv[i], "-o") && i + 1 < argc) {
            tts_outfd = open(argv[++i], O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (tts_outfd < 0) {
                perror(argv[i]);
                return 1;
            }
            only_rec = 0;
        }
        else if (!strcmp(argv[i], "-f") && i + 1 < argc) {
            if (speech_present() && speak_file(argv[++i]) < 0)
                perror(argv[i]);
            return 0;
        } else
            break;
    }
    if (phones) {
        char buf[200];
        for (; i < argc; i++)
            printf("%s: %s\n", argv[i], tts_phones(argv[i], buf, sizeof buf));
        return 0;
    }
    if (tts_outfd < 0 && !speech_present()) {
        fputs("say: no speech chip here (workstations have one, fileservers don't)\n", stderr);
        return 1;
    }
    if (i < argc && !strcmp(argv[i], "-")) {           /* standard input, a line at a time */
        while (fgets(text, sizeof text, stdin))
            if (spell_out)
                spell(text);
            else
                speak(text, only_rec);
        return 0;
    }
    for (; i < argc; i++) {
        unsigned l = strlen(argv[i]);
        if (n + l + 2 >= sizeof text)
            break;
        if (n)
            text[n++] = ' ';
        memcpy(text + n, argv[i], l);
        n += l;
    }
    text[n] = 0;
    if (spell_out)
        spell(text);
    else
        speak(text, only_rec);
    return 0;
}
