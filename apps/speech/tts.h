/*
 * tts.h - text-to-speech for the ICON workstation's TMS5220 speech chip.
 *
 *   tts_say(text)      speak any English text; returns 0, or -1 without the
 *                      diphone set (/lib/diphones.dat)
 *   tts_phones(word, buf, n)   the phones a word is spoken with (for -p)
 *
 * How it works:
 *   1. Each word is looked up in the exception dictionary /lib/tts.dic
 *      (common words that the rules get wrong, and Canadian
 *      pronunciations); otherwise the letter-to-sound rules in tts-rules.h
 *      turn its spelling into phones. Numbers are read out as words, and a
 *      word of one letter is said as the letter's name (Z is "zed").
 *   2. The phones are joined from diphones, recordings of every sound-to-sound
 *      join cut from the middle of one sound to the middle of the next, so
 *      that "cat" is pau-k, k-ae, ae-t, t-pau. make-diphones.py builds them
 *      from CMU's free flite synthesiser, already analysed into the chip's
 *      LPC frames.
 *   3. A falling pitch contour goes over each sentence (rising at the end of
 *      a question) and the frames are packed into the chip's bitstream and
 *      spoken a sentence at a time with speak_data().
 *
 * Build with -DTTS_HOST to compile on a PC: speech goes to tts_out (a file)
 * instead of the chip.
 */
#ifndef TTS_H
#define TTS_H

#include <fcntl.h>
#include <unistd.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
#include "tts-rules.h"

#ifndef TTS_HOST
#include "icon-speech.h"
static int tts_outfd = -1;               /* if set, the bitstream goes to this file instead */
static void tts_speak(const unsigned char *p, int n)
{
    if (tts_outfd >= 0)
        write(tts_outfd, p, n);
    else
        speak_data(p, n);
}
#else
#include <stdio.h>
static FILE *tts_out;
static void tts_speak(const unsigned char *p, int n)
{
    if (tts_out)
        fwrite(p, 1, n, tts_out);
}
#endif

#ifndef TTS_DIPHONES
#define TTS_DIPHONES    "/lib/diphones.dat"
#endif
#ifndef TTS_DICT
#define TTS_DICT        "/lib/tts.dic"
#endif
#define TTS_MAXPH       48              /* phones in the set */
#define TTS_MAXSENT     400             /* phones in one sentence */
#define TTS_BUF         6144            /* bitstream for one sentence */
#define TTS_WORD        40

static unsigned char tts_np;            /* phones in the set */
static char tts_names[TTS_MAXPH][4];
static unsigned char tts_index[TTS_MAXPH * TTS_MAXPH * 3];
static long tts_frames_at;              /* file offset of frame 0 */
static int tts_fd = -1, tts_dfd = -2;
static unsigned short tts_dict_off[677];        /* dictionary: where words starting aa..zz start */
static unsigned char tts_sent[TTS_MAXSENT];
static int tts_nsent;
static unsigned char tts_bits[TTS_BUF];
static unsigned tts_nbits;
static int tts_pitch = 100;             /* pitch, percent */

/* pitch period index table of the TMS5220 (samples at 8 kHz) */
static const unsigned char tts_ptab[64] = {
    0, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
    30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 44, 46, 48,
    50, 52, 53, 56, 58, 60, 62, 65, 68, 70, 72, 76, 78, 80, 84, 86,
    91, 94, 98, 101, 105, 109, 114, 118, 122, 127, 132, 137, 142, 148, 153, 159
};

static int tts_open(void)
{
    unsigned char hdr[8];
    int n;

    if (tts_fd >= 0)
        return 0;
    tts_fd = open(TTS_DIPHONES, O_RDONLY);
    if (tts_fd < 0)
        return -1;
    if (read(tts_fd, hdr, 8) != 8 || memcmp(hdr, "ICDP", 4) || hdr[4] > TTS_MAXPH)
        goto bad;
    tts_np = hdr[4];
    n = tts_np * 4;
    if (read(tts_fd, tts_names, n) != n)
        goto bad;
    n = tts_np * tts_np * 3;
    if (read(tts_fd, tts_index, n) != n)
        goto bad;
    tts_frames_at = 8L + tts_np * 4 + n;
    return 0;
bad:
    close(tts_fd);
    tts_fd = -1;
    return -1;
}

static int tts_phone(const char *name, int len)
{
    int i;

    for (i = 0; i < tts_np; i++)
        if (!strncmp(tts_names[i], name, len) && (len == 4 || !tts_names[i][len]))
            return i;
    return -1;
}

/* Append phones written as "k ae t" to tts_sent */
static void tts_add(const char *s)
{
    int n, p;

    while (*s) {
        while (*s == ' ')
            s++;
        for (n = 0; s[n] && s[n] != ' '; n++)
            ;
        if (n && (p = tts_phone(s, n)) >= 0 && tts_nsent < TTS_MAXSENT) {
            if (!(p == 0 && tts_nsent && tts_sent[tts_nsent - 1] == 0))   /* one pause at a time */
                tts_sent[tts_nsent++] = p;
        }
        s += n;
    }
}

/* ---- letter-to-sound rules ---- */

static const char *tts_txt;               /* the word, " WORD " */

static int tts_isvowel(char c) { return c && strchr("AEIOU", c) != 0; }
static int tts_iscons(char c) { return isupper((unsigned char) c) && !tts_isvowel(c); }

static int tts_left(const char *pat, int i)     /* i: last position of the context */
{
    int k;

    for (k = strlen(pat) - 1; k >= 0; k--) {
        char c = pat[k];
        if (isupper((unsigned char) c) || c == '\'') {
            if (i < 0 || tts_txt[i] != c) return 0;
            i--;
        } else if (c == ' ') {
            if (i >= 0 && isupper((unsigned char) tts_txt[i])) return 0;
            i--;
        } else if (c == '#') {
            if (i < 0 || !tts_isvowel(tts_txt[i])) return 0;
            for (i--; i >= 0 && tts_isvowel(tts_txt[i]); i--)
                ;
        } else if (c == ':') {
            while (i >= 0 && tts_iscons(tts_txt[i]))
                i--;
        } else if (c == '^') {
            if (i < 0 || !tts_iscons(tts_txt[i])) return 0;
            i--;
        } else if (c == '.') {
            if (i < 0 || !tts_txt[i] || !strchr("BDVGJLMNRWZ", tts_txt[i])) return 0;
            i--;
        } else if (c == '+') {
            if (i < 0 || !tts_txt[i] || !strchr("EIY", tts_txt[i])) return 0;
            i--;
        } else
            return 0;
    }
    return 1;
}

static int tts_right(const char *pat, int i)    /* i: first position of the context */
{
    for (; *pat; pat++) {
        char c = *pat, t = tts_txt[i];
        if (isupper((unsigned char) c) || c == '\'') {
            if (t != c) return 0;
            i++;
        } else if (c == ' ') {
            if (isupper((unsigned char) t)) return 0;
            if (t) i++;
        } else if (c == '#') {
            if (!tts_isvowel(t)) return 0;
            for (i++; tts_isvowel(tts_txt[i]); i++)
                ;
        } else if (c == ':') {
            while (tts_iscons(tts_txt[i]))
                i++;
        } else if (c == '^') {
            if (!tts_iscons(t)) return 0;
            i++;
        } else if (c == '.') {
            if (!t || !strchr("BDVGJLMNRWZ", t)) return 0;
            i++;
        } else if (c == '+') {
            if (!t || !strchr("EIY", t)) return 0;
            i++;
        } else if (c == '%') {                  /* E, ER, ES, ED, ELY, ING */
            if (t == 'E') {
                i++;
                if (tts_txt[i] == 'L' && tts_txt[i + 1] == 'Y')
                    i += 2;
                else if (tts_txt[i] == 'R' || tts_txt[i] == 'S' || tts_txt[i] == 'D')
                    i++;
            } else if (t == 'I' && tts_txt[i + 1] == 'N' && tts_txt[i + 2] == 'G')
                i += 3;
            else
                return 0;
        } else
            return 0;
    }
    return 1;
}

/* Phones of one word (upper case letters and ') by the rules */
static void tts_rules_word(const char *word)
{
    static char w[TTS_WORD + 3];
    int i, n = strlen(word);
    const struct tts_rule *r;

    w[0] = ' ';
    memcpy(w + 1, word, n);
    w[n + 1] = ' ';
    w[n + 2] = 0;
    tts_txt = w;
    for (i = 1; i <= n;) {
        char c = w[i];
        r = isupper((unsigned char) c) ? tts_rules[c - 'A'] : tts_punct;
        for (; r->match; r++) {
            int m = strlen(r->match);
            if (strncmp(w + i, r->match, m) == 0 && tts_left(r->left, i - 1) && tts_right(r->right, i + m)) {
                tts_add(r->out);
                i += m;
                break;
            }
        }
        if (!r->match)
            i++;
    }
}

/* ---- exception dictionary ----
 * /lib/tts.dic: "ICD2", u16 count, then 677 u16 offsets (where words starting
 * aa, ab, ... zz begin, then the end), then records sorted by word:
 *     u8 word length, word (lower case), u8 phone count, phone indices
 */
static int tts_dict(const char *word)
{
    unsigned char hdr[6], buf[256];
    unsigned at, end;
    int n = strlen(word), got, k, c = tolower((unsigned char) word[0]), c2;

    if (tts_dfd == -2) {
        tts_dfd = open(TTS_DICT, O_RDONLY);
        if (tts_dfd >= 0 && (read(tts_dfd, hdr, 6) != 6 || memcmp(hdr, "ICD2", 4)
                             || read(tts_dfd, tts_dict_off, sizeof tts_dict_off) != sizeof tts_dict_off)) {
            close(tts_dfd);
            tts_dfd = -1;
        }
    }
    if (tts_dfd < 0 || n < 2 || c < 'a' || c > 'z')
        return 0;
    c2 = tolower((unsigned char) word[1]);
    if (c2 < 'a' || c2 > 'z')
        return 0;
    k = (c - 'a') * 26 + c2 - 'a';
    at = tts_dict_off[k];
    end = tts_dict_off[k + 1];
    while (at < end) {                          /* read a block and scan it */
        got = end - at > sizeof buf ? sizeof buf : end - at;
        if (lseek(tts_dfd, (long) at, SEEK_SET) < 0 || read(tts_dfd, buf, got) != got)
            return 0;
        for (k = 0; k < got;) {
            int wl = buf[k], pl;
            if (k + 1 + wl >= got)
                break;
            pl = buf[k + 1 + wl];
            if (k + 2 + wl + pl > got)
                break;
            if (wl == n) {
                int j;
                for (j = 0; j < n && buf[k + 1 + j] == tolower((unsigned char) word[j]); j++)
                    ;
                if (j == n) {
                    unsigned char *ph = buf + k + 2 + wl;
                    for (j = 0; j < pl && tts_nsent < TTS_MAXSENT; j++)
                        if (ph[j] < tts_np)
                            tts_sent[tts_nsent++] = ph[j];
                    return 1;
                }
            }
            k += 2 + wl + pl;
        }
        if (k == 0)
            return 0;
        at += k;
    }
    return 0;
}

/* ---- words ---- */

static const char *const tts_letters[26] = {
    "ey", "b iy", "s iy", "d iy", "iy", "eh f", "jh iy", "ey ch", "ay", "jh ey", "k ey", "eh l", "eh m",
    "eh n", "ow", "p iy", "k y uw", "aa r", "eh s", "t iy", "y uw", "v iy", "d ah b ax l y uw", "eh k s",
    "w ay", "z eh d"
};
static const char *const tts_ones[20] = {
    "z iy r ow", "w ah n", "t uw", "th r iy", "f ao r", "f ay v", "s ih k s", "s eh v ax n", "ey t", "n ay n",
    "t eh n", "ih l eh v ax n", "t w eh l v", "th er t iy n", "f ao r t iy n", "f ih f t iy n",
    "s ih k s t iy n", "s eh v ax n t iy n", "ey t iy n", "n ay n t iy n"
};
static const char *const tts_tens[10] = {
    "", "", "t w eh n t iy", "th er d iy", "f ao r t iy", "f ih f t iy", "s ih k s t iy", "s eh v ax n t iy",
    "ey t iy", "n ay n t iy"
};

static void tts_number(long v)
{
    if (v >= 1000000L) {
        tts_number(v / 1000000L);
        tts_add("m ih l y ax n");
        v %= 1000000L;
        if (!v) return;
    }
    if (v >= 1000) {
        tts_number(v / 1000);
        tts_add("th aw z ax n d");
        v %= 1000;
        if (!v) return;
    }
    if (v >= 100) {
        tts_add(tts_ones[v / 100]);
        tts_add("hh ah n d r ax d");
        v %= 100;
        if (!v) return;
    }
    if (v >= 20) {
        tts_add(tts_tens[v / 10]);
        if (v % 10)
            tts_add(tts_ones[v % 10]);
    } else
        tts_add(tts_ones[v]);
}

static void tts_word(const char *word)
{
    char up[TTS_WORD + 1];
    int i, n = strlen(word);

    if (isdigit((unsigned char) word[0])) {
        long v = 0;
        if (n > 9) {                                    /* too long: digit by digit */
            for (i = 0; i < n; i++)
                tts_add(tts_ones[word[i] - '0']);
            return;
        }
        for (i = 0; i < n; i++)
            v = v * 10 + word[i] - '0';
        tts_number(v);
        return;
    }
    if (tts_dict(word))
        return;
    if (n == 1 && word[0] != 'a' && word[0] != 'A') {
        tts_add(tts_letters[toupper((unsigned char) word[0]) - 'A']);
        return;
    }
    for (i = 0; i < n; i++)
        up[i] = toupper((unsigned char) word[i]);
    up[n] = 0;
    tts_rules_word(up);
}

/* ---- frames to bitstream ---- */

static void tts_put(unsigned v, int w)          /* field MSB first; bytes filled from bit 0 */
{
    while (w--) {
        if (tts_nbits >> 3 >= TTS_BUF)
            return;
        if ((v >> w) & 1)
            tts_bits[tts_nbits >> 3] |= 1 << (tts_nbits & 7);
        tts_nbits++;
    }
}

static int tts_nearest_pitch(int period)
{
    int i, best = 1;

    for (i = 1; i < 64; i++)
        if (abs(tts_ptab[i] - period) < abs(tts_ptab[best] - period))
            best = i;
    return best;
}

/* Speak the phones in tts_sent; question: the pitch rises at the end */
static void tts_flush(int question)
{
    static const unsigned char widths[12] = {4, 6, 5, 5, 4, 4, 4, 4, 4, 3, 3, 3};
    unsigned char raw[7], f[12];
    long total = 0, done = 0;
    int i, j, k;

    if (tts_nsent == 0)
        return;
    if (tts_sent[0] != 0) {                     /* start and end on a pause */
        memmove(tts_sent + 1, tts_sent, tts_nsent < TTS_MAXSENT ? tts_nsent : TTS_MAXSENT - 1);
        tts_sent[0] = 0;
        if (tts_nsent < TTS_MAXSENT) tts_nsent++;
    }
    if (tts_sent[tts_nsent - 1] != 0) {
        if (tts_nsent == TTS_MAXSENT) tts_nsent--;
        tts_sent[tts_nsent++] = 0;
    }
    for (i = 0; i + 1 < tts_nsent; i++)
        total += tts_index[(tts_sent[i] * tts_np + tts_sent[i + 1]) * 3 + 2];
    memset(tts_bits, 0, sizeof tts_bits);
    tts_nbits = 0;
    for (i = 0; i + 1 < tts_nsent; i++) {
        unsigned char *ix = tts_index + (tts_sent[i] * tts_np + tts_sent[i + 1]) * 3;
        unsigned first = ix[0] | ix[1] << 8, count = ix[2];
        if (lseek(tts_fd, tts_frames_at + 7L * first, SEEK_SET) < 0)
            break;
        for (j = 0; j < (int) count; j++, done++) {
            int bit = 0;
            if (read(tts_fd, raw, 7) != 7)
                break;
            for (k = 0; k < 12; k++) {          /* unpack the fields, MSB first */
                unsigned v = 0;
                int w;
                for (w = 0; w < widths[k]; w++, bit++)
                    v = (v << 1) | ((raw[bit >> 3] >> (7 - (bit & 7))) & 1);
                f[k] = v;
            }
            if (f[1]) {                         /* voiced: put it on the contour */
                long p = 72 + 18 * done / (total ? total : 1);  /* 111 Hz falling to 89 Hz */
                if (question && done * 5 > total * 4)
                    p = 72 - 20 * (done * 5 - total * 4) / (total ? total : 1);
                p = p * tts_pitch / 100;
                f[1] = tts_nearest_pitch((int) p);
            }
            tts_put(f[0], 4);
            if (f[0] == 0)
                continue;
            tts_put(0, 1);                      /* repeat */
            tts_put(f[1], 6);
            for (k = 2; k < (f[1] ? 12 : 6); k++)
                tts_put(f[k], widths[k]);
        }
        if (tts_nbits > (TTS_BUF - 16) * 8u)
            break;
    }
    tts_put(15, 4);                             /* stop frame */
    tts_speak(tts_bits, (tts_nbits + 7) >> 3);
    tts_nsent = 0;
}

/* Speak any text */
static int tts_say(const char *s)
{
    char word[TTS_WORD + 1];
    int n;

    if (tts_open() < 0)
        return -1;
    tts_nsent = 0;
    while (*s) {
        if (isalnum((unsigned char) *s)) {
            n = 0;
            while (isalnum((unsigned char) *s) || (*s == '\'' && isalpha((unsigned char) s[1]))) {
                if (n < TTS_WORD && !(n && isdigit((unsigned char) *s) != isdigit((unsigned char) word[n - 1])))
                    word[n++] = *s;
                else if (n && isdigit((unsigned char) *s) != isdigit((unsigned char) word[n - 1]))
                    break;
                s++;
            }
            word[n] = 0;
            if (tts_nsent > TTS_MAXSENT - 30)
                tts_flush(0);
            tts_word(word);
            continue;
        }
        if (*s == '.' || *s == '!' || *s == '?' || *s == ';' || *s == '\n')
            tts_flush(*s == '?');
        else if (*s == ',' || *s == ':' || *s == '(' || *s == ')' || *s == '"')
            tts_add("pau");
        s++;
    }
    tts_flush(0);
    return 0;
}

/* The phones of a word, as text, for showing */
static inline char *tts_phones(const char *word, char *buf, int size)
{
    int i, n = 0;

    buf[0] = 0;
    if (tts_open() < 0)
        return buf;
    tts_nsent = 0;
    tts_word(word);
    for (i = 0; i < tts_nsent && n + 6 < size; i++) {
        int l = 0;
        while (l < 4 && tts_names[tts_sent[i]][l]) l++;
        if (n) buf[n++] = ' ';
        memcpy(buf + n, tts_names[tts_sent[i]], l);
        n += l;
    }
    buf[n] = 0;
    tts_nsent = 0;
    return buf;
}

#endif
