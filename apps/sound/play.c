/*
 * play - play WAV files through the ICON2's sound DAC.
 *
 *   play FILE.wav...       one after the other (- reads standard input)
 *
 * PCM, 8 or 16 bits, mono or stereo (mixed to mono), 2000 to 48000 samples a
 * second. The file is read while it plays, so it can be any length, as long
 * as the disk keeps up: 8000 Hz 8-bit mono needs 8 KB a second. Ctrl-C stops.
 *
 * The sound goes round up to four 32 KB buffers. The DMA stops at the end of
 * one and this program starts the next, so shortly before an end it stops
 * reading and waits for it: then a sample or two are late at most. A disk that
 * is too slow makes pauses, which are counted and reported.
 *
 * It replaces ELKS's own play, which needs a PC sound card (/dev/dsp).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <malloc.h>
#include <sys/time.h>
#include "icon-dac.h"

#define NBUF        4
#define BUFWORDS    16384U              /* 32 KB, 2 s at 8000 Hz */
#define INSIZE      1024                /* read at a time */

static unsigned buf[NBUF];              /* segments, or 0 */
static unsigned words[NBUF];            /* samples in each full one */
static int nbuf;                        /* how many there are */
static int head, tail, full;            /* being filled, playing (or next), full ones */
static unsigned at;                     /* samples in the one being filled */
static int playing, eof;
static unsigned pauses;

static unsigned char in[INSIZE];
static int fd;
static const char *name;
static int bits, channels, framesize;
static unsigned long left;              /* sound data still to read */

static long ms(void)
{
    struct timeval t;
    gettimeofday(&t, 0);
    return (t.tv_sec & 0xFFFFFL) * 1000L + t.tv_usec / 1000;
}

static void on_signal(int sig)
{
    dac_stop();
    _exit(128 + sig);
}

/* read n bytes unless the file ends first */
static int get(unsigned char *p, int n)
{
    int got = 0, r;

    while (got < n) {
        r = read(fd, p + got, n - got);
        if (r < 0) {
            perror(name);
            break;
        }
        if (r == 0)
            break;
        got += r;
    }
    return got;
}

static unsigned get16(const unsigned char *p) { return p[0] | p[1] << 8; }
static unsigned long get32(const unsigned char *p) { return get16(p) | (unsigned long) get16(p + 2) << 16; }

static int bad(const char *why)
{
    fprintf(stderr, "play: %s: %s\n", name, why);
    return -1;
}

/* read up to the sound data; the sample rate, or -1 */
static long header(void)
{
    unsigned long size, rate = 0;
    unsigned fmt;
    int n;

    if (get(in, 12) != 12 || memcmp(in, "RIFF", 4) || memcmp(in + 8, "WAVE", 4))
        return bad("not a WAV file");
    for (;;) {
        if (get(in, 8) != 8)
            return bad("no sound in it");
        size = get32(in + 4);
        if (!memcmp(in, "data", 4))
            break;
        if (!memcmp(in, "fmt ", 4)) {
            if (size < 16 || size > INSIZE - 1)
                return bad("not a WAV file");
            n = (int) size + (int) (size & 1);
            if (get(in, n) != n)
                return bad("cut short");
            fmt = get16(in);
            if (fmt == 0xFFFE && size >= 26)    /* "extensible": the real one is inside */
                fmt = get16(in + 24);
            channels = get16(in + 2);
            rate = get32(in + 4);
            bits = get16(in + 14);
            if (fmt != 1 || (bits != 8 && bits != 16) || (channels != 1 && channels != 2))
                return bad("only 8 or 16-bit PCM, mono or stereo");
            if (rate < 2000 || rate > 48000L)
                return bad("only 2000 to 48000 samples a second");
            continue;
        }
        for (size += size & 1; size; size -= n) {
            n = size > INSIZE ? INSIZE : (int) size;
            if (get(in, n) != n)
                return bad("no sound in it");
        }
    }
    if (!rate)
        return bad("no format in it");
    framesize = channels * (bits / 8);
    left = size && size != 0xFFFFFFFFUL ? size : 0xFFFFFFFFUL;  /* unknown: to the end */
    return rate;
}

/* n frames of the file from in[] as signed words at out */
static void convert(short __far *out, int n)
{
    const unsigned char *p = in;
    const short *s = (const short *) in;

    if (bits == 8) {
        if (channels == 1)
            while (n--)
                *out++ = (*p++ << 8) ^ 0x8000;
        else
            for (; n--; p += 2)
                *out++ = ((p[0] + p[1]) << 7) ^ 0x8000;
    } else if (channels == 1)
        while (n--)
            *out++ = *s++;
    else
        for (; n--; s += 2)
            *out++ = (s[0] >> 1) + (s[1] >> 1);
}

/* read a little more into the buffer being filled */
static void fill(void)
{
    unsigned n = INSIZE, room;

    room = BUFWORDS - at;
    if (room < n / framesize)
        n = room * framesize;
    if (n > left)
        n = (unsigned) left - (unsigned) left % framesize;
    if (n) {
        room = n;
        n = get(in, n);
        left -= n;
        if (n < room)
            left = 0;
        n /= framesize;
        convert((short __far *) (((unsigned long) buf[head] << 16) + at * 2), n);
        at += n;
    }
    if (left < (unsigned) framesize)
        eof = 1;
    if (at == BUFWORDS || (eof && at)) {
        words[head] = at;
        at = 0;
        head = (head + 1) % nbuf;
        full++;
    }
}

/* the buffer that was playing has ended: on with the next, if it is ready */
static void next(void)
{
    if (playing) {
        tail = (tail + 1) % nbuf;
        full--;
    }
    playing = full > 0;
    if (playing)
        dac_play(buf[tail], words[tail]);
}

static int play(void)
{
    long rate, t0, t, slowest = 10, togo;
    unsigned long filled = 0;
    int start = 1;                      /* full buffers wanted before it starts */
    unsigned was;

    if ((rate = header()) < 0)
        return 1;
    if (!(rate = dac_rate((unsigned) rate)))
        return 1;
    head = tail = full = at = playing = eof = pauses = 0;
    t0 = ms();
    while (!eof || full) {
        if (!eof && full < nbuf) {
            was = at;
            t = ms();
            fill();
            t = ms() - t;
            if (t > slowest)            /* (a long wait now and then isn't the rule) */
                slowest = t < 400 ? t : 400;
            filled += (at > was ? at : at + BUFWORDS) - was;
        } else if (playing && !eof)
            usleep(10000L);
        if (!playing) {
            /* start with one buffer if the disk is quicker than the sound,
             * else with all of them; after a pause, with all of them too */
            if (full && !eof && start == 1 && (ms() - t0) * (rate / 100) / 10 > (long) (filled - filled / 4))
                start = nbuf;
            if (full >= start || (eof && full))
                next();
            continue;
        }
        if (!dac_busy()) {              /* it ended while we were reading */
            next();
            if (!playing && !eof) {
                pauses++;
                start = nbuf;
            }
            continue;
        }
        togo = dac_left() * 1000L / rate;
        if (eof && togo > 100) {
            usleep(20000L);
            continue;
        }
        if ((full > 1 || eof) && togo < 2 * slowest + 30) {
            while (dac_busy())
                ;
            next();
        }
    }
    dac_stop();
    if (pauses)
        fprintf(stderr, "play: %s: the disk was too slow, %u pause%s\n",
                name, pauses, pauses == 1 ? "" : "s");
    return 0;
}

int main(int argc, char **argv)
{
    int i, status = 0;
    unsigned short seg;

    if (argc < 2 || (argv[1][0] == '-' && argv[1][1])) {
        fputs("usage: play FILE.wav...    (- is standard input)\n", stderr);
        return 2;
    }
    if (!dac_present()) {
        fputs("play: this machine has no sampled sound (only an ICON2 has)\n", stderr);
        return 1;
    }
    if (dac_busy()) {
        fputs("play: another program is using the sound\n", stderr);
        return 1;
    }
    while (nbuf < NBUF && _fmemalloc(BUFWORDS / 8, &seg) == 0)
        buf[nbuf++] = seg;
    if (nbuf < 2) {
        fputs("play: not enough memory\n", stderr);
        return 1;
    }
    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGHUP, on_signal);
    signal(SIGQUIT, on_signal);
    for (i = 1; i < argc; i++) {
        name = argv[i];
        if (!strcmp(name, "-"))
            fd = 0;
        else if ((fd = open(name, O_RDONLY)) < 0) {
            perror(name);
            status = 1;
            continue;
        }
        status |= play();
        if (fd)
            close(fd);
    }
    return status;
}
