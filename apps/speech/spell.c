/*
 * spell - a spelling game for the ICON, in the spirit of the talking
 * spelling toys of the late 1970s.
 *
 * The ICON says a word; type its spelling and press Return. Each letter is
 * spoken as you type it. Two tries a word, ten words a game.
 *
 *   HELP (or ?)   hear the word again
 *   Backspace     rub out a letter
 *   ESC, Ctrl-C   stop
 *
 *   spell                 the recorded words in /lib/speech.dat (the w_ entries)
 *   spell WORD...         your own words, said by text-to-speech
 *   spell -f FILE         your own words from a file, any number to a line
 *
 * Needs a workstation (the fileserver has no speech chip).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <time.h>
#include <signal.h>
#include <termios.h>
#include "icon-speech.h"
#include "tts.h"

#define ROUNDS  10
#define MAXW    100

static char words[MAXW][16];
static int nwords;
static int own_words;              /* from the command line: say them by text-to-speech */
static struct termios saved;

static void restore(void)
{
    tcsetattr(0, TCSANOW, &saved);
}

static void quit(int sig)
{
    restore();
    printf("\n");
    exit(0);
}

static void say(const char *name)
{
    speak_word(name);
}

static void say_letter(int c)
{
    char s[2];
    s[0] = tolower(c);
    s[1] = 0;
    say(s);
}

static void say_word(const char *w)
{
    char name[20];
    if (!own_words) {
        strcpy(name, "w_");
        strcat(name, w);
        if (speak_word(name) == 0)
            return;
    }
    if (tts_say(w) < 0)
        speak_word(w);
}

static void add_word(const char *w)
{
    int n = 0;
    char buf[16];

    for (; *w && n < 15; w++)
        if (isalpha(*w))
            buf[n++] = tolower(*w);
    buf[n] = 0;
    if (n && nwords < MAXW)
        strcpy(words[nwords++], buf);
}

static void load_file(const char *path)
{
    char line[128], *p;
    FILE *f = fopen(path, "r");

    if (!f) {
        perror(path);
        exit(1);
    }
    while (fgets(line, sizeof line, f))
        for (p = strtok(line, " \t\r\n,"); p; p = strtok(NULL, " \t\r\n,"))
            add_word(p);
    fclose(f);
}

static void load_words(void)
{
    int i, n = speech_count();

    for (i = 0; i < n && nwords < MAXW; i++) {
        const char *w = speech_name(i);
        if (w[0] == 'w' && w[1] == '_')
            strcpy(words[nwords++], w + 2);
    }
}

/* Read a spelling. Returns its length, or -1 to stop the game. */
static int get_answer(char *buf, int max, const char *word)
{
    int n = 0, c, esc = 0;

    for (;;) {
        c = getchar();
        if (c == EOF || c == 3)
            return -1;
        if (esc) {                      /* HELP key: ESC [ 2 8 ~ */
            if (c == '~') {
                esc = 0;
                say_word(word);
            } else if (!(c == '[' || isdigit(c)))
                esc = 0;
            continue;
        }
        if (c == 27) {
            c = getchar();
            if (c != '[')
                return -1;              /* ESC on its own: stop */
            esc = 1;
            continue;
        }
        if (c == '?') {
            say_word(word);
            continue;
        }
        if (c == '\r' || c == '\n') {
            buf[n] = 0;
            printf("\n");
            return n;
        }
        if ((c == 8 || c == 127) && n > 0) {
            n--;
            printf("\b \b");
            fflush(stdout);
            continue;
        }
        if (isalpha(c) && n < max - 1) {
            buf[n++] = tolower(c);
            putchar(toupper(c));
            fflush(stdout);
            say_letter(c);
        }
    }
}

static void spell_out(const char *w)
{
    const char *p;

    if (sp_chip()) {                        /* show each letter as it is said */
        for (; *w; w++) {
            putchar(toupper(*w));
            fflush(stdout);
            say_letter(*w);
        }
    } else {                                /* the software voice takes them all at once */
        for (p = w; *p; p++)
            putchar(toupper(*p));
        fflush(stdout);
        speak_letters(w);
    }
    printf("\n");
}

int main(int argc, char **argv)
{
    struct termios t;
    char ans[20];
    int round, score = 0, used[MAXW], rounds;

    if (!speech_present()) {
        fputs("spell: needs a workstation; the fileserver has no speech chip\n", stderr);
        return 1;
    }
    if (argc > 2 && !strcmp(argv[1], "-f"))
        load_file(argv[2]);
    else {
        int i;
        for (i = 1; i < argc; i++)
            add_word(argv[i]);
    }
    own_words = nwords > 0;
    if (!own_words)
        load_words();
    if (nwords == 0) {
        fputs("spell: no words given and none in " SPEECH_LIB "\n", stderr);
        return 1;
    }
    rounds = nwords < ROUNDS ? nwords : ROUNDS;
    srand((unsigned) time(NULL));
    memset(used, 0, sizeof used);

    tcgetattr(0, &saved);
    t = saved;
    t.c_lflag &= ~(ICANON | ECHO);
    t.c_cc[VMIN] = 1;
    t.c_cc[VTIME] = 0;
    tcsetattr(0, TCSANOW, &t);
    signal(SIGINT, quit);
    setvbuf(stdin, NULL, _IONBF, 0);

    printf("\n   * * *  S P E L L  * * *\n\n");
    printf("Listen, then type the word and press RETURN.\n");
    printf("HELP or ? says the word again. ESC stops.\n\n");
    say("g_hello");

    for (round = 1; round <= rounds; round++) {
        int w, tries;
        do
            w = rand() % nwords;
        while (used[w]);
        used[w] = 1;

        printf("Word %d of %d: ", round, rounds);
        fflush(stdout);
        if (round > 1)
            say("g_next");
        say("spell");
        say_word(words[w]);
        for (tries = 0; tries < 2; tries++) {
            int n = get_answer(ans, sizeof ans, words[w]);
            if (n < 0)
                quit(0);
            if (!strcmp(ans, words[w])) {
                printf("   Right!\n\n");
                say("g_correct");
                score++;
                break;
            }
            if (tries == 0) {
                printf("   Not quite - try again: ");
                fflush(stdout);
                say("g_tryagain");
                say_word(words[w]);
            } else {
                printf("   The answer is: ");
                fflush(stdout);
                say("g_answer");
                spell_out(words[w]);
                say_word(words[w]);
                printf("\n");
            }
        }
    }
    printf("You got %d out of %d.\n", score, rounds);
    say("g_score");
    {
        char num[4];
        sprintf(num, "%d", score);
        say(num);
    }
    say("g_outof");
    {
        char num[4];
        sprintf(num, "%d", rounds);
        say(num);
    }
    say("g_bye");
    restore();
    return 0;
}
