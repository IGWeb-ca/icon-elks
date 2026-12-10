/*
 * icon-speech.h - talk through the ICON workstation's TMS5220 speech chip.
 *
 * The chip is on port FA01: writes are commands or speech data, reads give
 * the status (bit 7 talking, bit 6 buffer low, bit 5 buffer empty). Speech
 * data is the chip's own LPC bitstream (make-vocab.sh builds it). After the
 * Speak External command (60h) the chip takes the data through a 16-byte
 * FIFO and starts talking once more than 8 bytes are in; this code keeps
 * the FIFO topped up by polling the status, so no interrupt is needed.
 *
 *   speech_present()           1 if this machine can speak (ICON workstations, ICON2s)
 *   speak_data(buf, n)         speak LPC bytes; returns when done
 *   speak_file(path)           speak a file holding one LPC bitstream
 *   speak_word(name)           speak a phrase from /lib/speech.dat; -1 if none
 *   speak_letters(word)        spell a word out, with no waits between letters
 *   speech_count()             phrases in the library
 *   speech_name(i)             the i-th phrase's name
 *
 * Fileservers have no speech chip: speech_present() is 0 and speaking
 * returns at once.
 *
 * The ICON2 has no speech chip either, but it has a sound DAC fed by the
 * 80186's DMA channel 0 (ports F7E0-F7E8). There this file plays the same
 * LPC data through a TMS5220-style synthesizer in software (sp_soft below):
 * 8000 samples a second, rendered into memory a little ahead of the DMA,
 * so speech starts a moment later than on the ICON.
 */
#ifndef ICON_SPEECH_H
#define ICON_SPEECH_H

#include <fcntl.h>
#include <unistd.h>
#include <string.h>

#define SPEECH_PORT     0xFA01
#ifndef SPEECH_LIB
#define SPEECH_LIB      "/lib/speech.dat"
#endif
#define SPEECH_MAX      4096    /* longest phrase, in bytes */
#define SPEECH_NAMES    200     /* most phrases in the library */

#ifdef SPEECH_HOST                      /* testing on a PC: a chip that is always ready */
static inline unsigned char sp_status(void) { return 0x40; }
static inline void sp_write(unsigned char v) { (void) v; }
#else
/* The port value goes through a 16-bit variable: with a char, ia16-elf-gcc
 * may pick AH for the "a" constraint, while IN and OUT use AL. */
static inline unsigned char sp_status(void)
{
    unsigned short v;
    asm volatile ("inb %%dx,%%al" : "=a" (v) : "d" (SPEECH_PORT));
    return v & 0xFF;
}

static inline void sp_write(unsigned char v)
{
    unsigned short w = v;
    asm volatile ("outb %%al,%%dx" : : "a" (w), "d" (SPEECH_PORT));
}
#endif

static inline int sp_chip(void)
{
    unsigned char s = sp_status();
    return s != 0xFF && (s & 0x1F) == 0;
}

#ifdef SPEECH_HOST
static inline int sp_dac(void) { return 0; }
static inline void sp_soft(const unsigned char *p, int n) { (void) p; (void) n; }
#else
#include <stdlib.h>
#include <malloc.h>
#include <sys/time.h>

/* 1 on an ICON2 (the ICON BIOS: INT 10h AX=4003h gives DX = 1) */
static int sp_dac(void)
{
    static int known = -1;
    unsigned ax = 0x4003, bx = 0, cx = 0, dx = 0;

    if (known < 0) {
        asm volatile ("push %%es\n\tpush %%bp\n\tint $0x10\n\tpop %%bp\n\tpop %%es"
                      : "+a" (ax), "+b" (bx), "+c" (cx), "+d" (dx) : : "si", "di", "memory", "cc");
        known = cx == ('C' << 8 | 'I') && dx == 1;
    }
    return known;
}

static inline void sp_outw(unsigned port, unsigned v)
{
    asm volatile ("outw %%ax,%%dx" : : "a" (v), "d" (port));
}

static inline void sp_outb(unsigned port, unsigned short v)
{
    asm volatile ("outb %%al,%%dx" : : "a" (v), "d" (port));
}

static inline unsigned sp_inw(unsigned port)
{
    unsigned v;
    asm volatile ("inw %%dx,%%ax" : "=a" (v) : "d" (port));
    return v;
}

/*
 * The TMS5220's own parameter tables (from its data sheet and patents; the
 * values as MAME's tms5110r.hxx lists them, BSD-3-Clause): energy, pitch
 * period in samples, the ten reflection coefficients (x 512), and the chirp
 * that excites voiced sounds.
 */
static const unsigned char sp_energy[16] = { 0, 1, 2, 3, 4, 6, 8, 11, 16, 23, 33, 47, 63, 85, 114, 0 };
static const unsigned char sp_pitch[64] = {
    0, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29,
    30, 31, 32, 33, 34, 35, 36, 37, 38, 39, 40, 41, 42, 44, 46, 48,
    50, 52, 53, 56, 58, 60, 62, 65, 68, 70, 72, 76, 78, 80, 84, 86,
    91, 94, 98, 101, 105, 109, 114, 118, 122, 127, 132, 137, 142, 148, 153, 159
};
static const short sp_k1[32] = {
    -501, -498, -497, -495, -493, -491, -488, -482, -478, -474, -469, -464, -459, -452, -445, -437,
    -412, -380, -339, -288, -227, -158, -81, -1, 80, 157, 226, 287, 337, 379, 411, 436
};
static const short sp_k2[32] = {
    -328, -303, -274, -244, -211, -175, -138, -99, -59, -18, 24, 64, 105, 143, 180, 215,
    248, 278, 306, 331, 354, 374, 392, 408, 422, 435, 445, 455, 463, 470, 476, 506
};
static const short sp_k3_10[8][16] = {
    { -441, -387, -333, -279, -225, -171, -117, -63, -9, 45, 98, 152, 206, 260, 314, 368 },
    { -328, -273, -217, -161, -106, -50, 5, 61, 116, 172, 228, 283, 339, 394, 450, 506 },
    { -328, -282, -235, -189, -142, -96, -50, -3, 43, 90, 136, 182, 229, 275, 322, 368 },
    { -256, -212, -168, -123, -79, -35, 10, 54, 98, 143, 187, 232, 276, 320, 365, 409 },
    { -308, -260, -212, -164, -117, -69, -21, 27, 75, 122, 170, 218, 266, 314, 361, 409 },
    { -256, -161, -66, 29, 124, 219, 314, 409 },
    { -256, -176, -96, -15, 65, 146, 226, 307 },
    { -205, -132, -59, 14, 87, 160, 234, 307 }
};
static const signed char sp_chirp[52] = {
    0x00, 0x03, 0x0f, 0x28, 0x4c, 0x6c, 0x71, 0x50, 0x25, 0x26, 0x4c, 0x44, 0x1a, 0x32, 0x3b, 0x13,
    0x37, 0x1a, 0x25, 0x1f, 0x1d
};
static const unsigned char sp_kbits[10] = { 5, 5, 4, 4, 4, 4, 4, 3, 3, 3 };

/* the bitstream: fields most significant bit first, each byte from bit 0;
 * past the end it reads as ones (a stop frame), as the chip does */
static const unsigned char *sp_src;
static unsigned sp_len, sp_pos;

static unsigned sp_bits(int w)
{
    unsigned v = 0, i;

    while (w--) {
        i = sp_pos >> 3;
        v = (v << 1) | (i < sp_len ? (sp_src[i] >> (sp_pos & 7)) & 1 : 1);
        sp_pos++;
    }
    return v;
}

struct sp_frame {
    unsigned char e, p, rep;        /* energy and pitch indices; a repeat frame */
    unsigned char k[10];
};

/* the next frame; 0 at the stop frame */
static int sp_next(struct sp_frame *f)
{
    int i;

    f->e = sp_bits(4);
    if (f->e == 15)
        return 0;
    f->rep = 0;
    if (f->e == 0)
        return 1;
    f->rep = sp_bits(1);
    f->p = sp_bits(6);
    if (f->rep)
        return 1;
    for (i = 0; i < 10; i++)
        f->k[i] = i < 4 || f->p ? sp_bits(sp_kbits[i]) : 0;
    return 1;
}

static short sp_k(int i, int idx)
{
    return i == 0 ? sp_k1[idx] : i == 1 ? sp_k2[idx] : sp_k3_10[i - 2][idx];
}

/* The lattice filter, one sample: BX = the excitation in, the output out;
 * SI -> k[] (the coefficients x 32768, i.e. x 512 << 6), DI -> x[] (the
 * filter's state). Stage i, from the top: u(i) = u(i+1) - k(i) x(i), then
 * x(i+1) = x(i) + k(i) u(i) before x(i) changes; x(0) = u(0). Ten stages for
 * voiced sounds, four for unvoiced (k5-k10 are 0 then). Generated. */
#define SP_LAT10 \
    "movw 18(%%si),%%ax; imulw 18(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 16(%%si),%%ax; imulw 16(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 16(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 16(%%di),%%dx; movw %%dx,18(%%di)\n\t" \
    "movw 14(%%si),%%ax; imulw 14(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 14(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 14(%%di),%%dx; movw %%dx,16(%%di)\n\t" \
    "movw 12(%%si),%%ax; imulw 12(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 12(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 12(%%di),%%dx; movw %%dx,14(%%di)\n\t" \
    "movw 10(%%si),%%ax; imulw 10(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 10(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 10(%%di),%%dx; movw %%dx,12(%%di)\n\t" \
    "movw 8(%%si),%%ax; imulw 8(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 8(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 8(%%di),%%dx; movw %%dx,10(%%di)\n\t" \
    "movw 6(%%si),%%ax; imulw 6(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 6(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 6(%%di),%%dx; movw %%dx,8(%%di)\n\t" \
    "movw 4(%%si),%%ax; imulw 4(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 4(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 4(%%di),%%dx; movw %%dx,6(%%di)\n\t" \
    "movw 2(%%si),%%ax; imulw 2(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 2(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 2(%%di),%%dx; movw %%dx,4(%%di)\n\t" \
    "movw 0(%%si),%%ax; imulw 0(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 0(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 0(%%di),%%dx; movw %%dx,2(%%di)\n\t" \
    "movw %%bx,(%%di)\n\t"

#define SP_LAT4 \
    "movw 6(%%si),%%ax; imulw 6(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 6(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 6(%%di),%%dx; movw %%dx,8(%%di)\n\t" \
    "movw 4(%%si),%%ax; imulw 4(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 4(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 4(%%di),%%dx; movw %%dx,6(%%di)\n\t" \
    "movw 2(%%si),%%ax; imulw 2(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 2(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 2(%%di),%%dx; movw %%dx,4(%%di)\n\t" \
    "movw 0(%%si),%%ax; imulw 0(%%di); shlw $1,%%ax; rclw $1,%%dx; subw %%dx,%%bx\n\t" \
    "movw 0(%%si),%%ax; imulw %%bx; shlw $1,%%ax; rclw $1,%%dx; addw 0(%%di),%%dx; movw %%dx,2(%%di)\n\t" \
    "movw %%bx,(%%di)\n\t"

static short sp_kq[10], sp_xs[11];

#define SP_RATE         8000
#define SP_FRAME        200             /* samples a frame (25 ms) */
#define SP_CHUNK        160             /* frames a buffer: 64000 bytes, 4 s */
#define SP_AHEAD        400             /* frames looked ahead at (10 s) */
#define SP_GAP          2               /* silent frames between spelled letters */
#define SP_DMA          0xFFC0          /* 80186 DMA channel 0 */

/* the sound clock: 20 MHz / 20 / 125 = 8000 samples a second, through DMA 0 */
static void sp_play(unsigned seg, unsigned words)
{
    unsigned long a = (unsigned long) seg << 4;

    sp_outw(SP_DMA + 10, 0);                /* control: stop */
    sp_outw(SP_DMA + 0, (unsigned) a);      /* source: the buffer */
    sp_outw(SP_DMA + 2, (unsigned) (a >> 16));
    sp_outw(SP_DMA + 4, 0xF7E8);            /* destination: the DAC */
    sp_outw(SP_DMA + 6, 0);
    sp_outw(SP_DMA + 8, words);
    sp_outb(0xF7E2, 19);
    sp_outb(0xF7E4, 124);
    sp_outb(0xF7E6, 49);                    /* output filter, 4 kHz */
    /* words, memory (incrementing) to an I/O port, synchronised to the
     * destination's requests, stop at the end, no interrupt; start */
    sp_outw(SP_DMA + 10, 0x76A7);
    sp_outb(0xF7E0, 1);                     /* the sample clock on */
}

static unsigned sp_left(void)               /* words not yet played */
{
    return sp_inw(SP_DMA + 8);
}

static void sp_stop(void)
{
    sp_outb(0xF7E0, 0);
    sp_outw(SP_DMA + 10, 0);
}


/* synthesizer state, carried from frame to frame as in the chip */
static int sp_ce, sp_cp, sp_ck[10];         /* current energy, pitch, k (x 512) */
static int sp_olde = 1, sp_oldp = 1;        /* last frame silent, unvoiced */
static int sp_pe;                           /* energy one sample late, as the chip */
static int sp_quiet;                        /* the filter has died away */
static unsigned sp_pc, sp_rng = 0x1FFF;     /* pitch counter, noise */

static long sp_ms(void)
{
    struct timeval t;
    gettimeofday(&t, 0);
    return t.tv_sec * 1000L + t.tv_usec / 1000;
}

/* 25 samples of one interpolation step, into out[]. Excitation: for voiced
 * sounds the chirp, restarted every pitch period; for unvoiced ones noise,
 * +-64. It is scaled by the energy one sample late, as in the chip; the
 * output is clipped to 12 bits, as the chip's DAC, and widened to 16. */
static unsigned sp_oseg, sp_ooff;

static void sp_block(unsigned short __far *out)
{
    int s, a, b;

    if (sp_quiet && !sp_ce && !sp_pe) {     /* silence: nothing to compute */
        for (s = 0; s < SP_FRAME / 8; s++)
            out[s] = 0;
        return;
    }
    sp_oseg = (unsigned) ((unsigned long) out >> 16);
    sp_ooff = (unsigned) (unsigned long) out;
    if (sp_oldp) {
        asm volatile (
            "push %%ds\n\tpush %%ss\n\tpop %%ds\n\t"  /* (DS may hold the buffer's segment) */
            "push %%es\n\tmovw %[os],%%ax\n\tmovw %%ax,%%es\n\tpush %%bp\n\tmovw %[oo],%%bp\n\t"
            "movw $25,%%cx\n"
            "1:\tmovw %[pe],%%bx\n\t"           /* noise: +-64 x energy / 8 */
            "shlw $1,%%bx\n\tshlw $1,%%bx\n\tshlw $1,%%bx\n\t"
            "shrw $1,%[rng]\n\tjnc 2f\n\txorw $0xB400,%[rng]\n\tnegw %%bx\n"
            "2:\tmovw %[ce],%%ax\n\tmovw %%ax,%[pe]\n\t"
            SP_LAT4
            "cmpw $2047,%%bx\n\tjle 3f\n\tmovw $2047,%%bx\n"
            "3:\tcmpw $-2048,%%bx\n\tjge 4f\n\tmovw $-2048,%%bx\n"
            "4:\tshlw $1,%%bx\n\tshlw $1,%%bx\n\tshlw $1,%%bx\n\tshlw $1,%%bx\n\t"
            "movw %%bx,%%es:(%%bp)\n\taddw $2,%%bp\n\t"
            "decw %%cx\n\tjz 9f\n\tjmp 1b\n"     /* (too far for LOOP) */
            "9:\tpop %%bp\n\tpop %%es\n\tpop %%ds"
            : [pe] "+m" (sp_pe), [rng] "+m" (sp_rng)
            : [ce] "m" (sp_ce), [os] "m" (sp_oseg), [oo] "m" (sp_ooff), "S" (sp_kq), "D" (sp_xs)
            : "ax", "bx", "cx", "dx", "memory", "cc");
        sp_pc = 0;
    } else {
        asm volatile (
            "push %%ds\n\tpush %%ss\n\tpop %%ds\n\t"  /* (DS may hold the buffer's segment) */
            "push %%es\n\tmovw %[os],%%ax\n\tmovw %%ax,%%es\n\tpush %%bp\n\tmovw %[oo],%%bp\n\t"
            "movw $25,%%cx\n"
            "1:\tmovw %[pc],%%bx\n\t"           /* the chirp: x energy / 8 */
            "cmpw $51,%%bx\n\tjbe 2f\n\tmovw $51,%%bx\n"
            "2:\tmovb %[ch](%%bx),%%al\n\tcbw\n\t"
            "imulw %[pe]\n\t"
            "sarw $1,%%ax\n\tsarw $1,%%ax\n\tsarw $1,%%ax\n\t"
            "movw %%ax,%%bx\n\t"
            "movw %[ce],%%ax\n\tmovw %%ax,%[pe]\n\t"
            "incw %[pc]\n\tmovw %[pc],%%ax\n\tcmpw %[cp],%%ax\n\tjb 3f\n\tmovw $0,%[pc]\n"
            "3:\t"
            SP_LAT10
            "cmpw $2047,%%bx\n\tjle 4f\n\tmovw $2047,%%bx\n"
            "4:\tcmpw $-2048,%%bx\n\tjge 5f\n\tmovw $-2048,%%bx\n"
            "5:\tshlw $1,%%bx\n\tshlw $1,%%bx\n\tshlw $1,%%bx\n\tshlw $1,%%bx\n\t"
            "movw %%bx,%%es:(%%bp)\n\taddw $2,%%bp\n\t"
            "decw %%cx\n\tjz 9f\n\tjmp 1b\n"
            "9:\tpop %%bp\n\tpop %%es\n\tpop %%ds"
            : [pe] "+m" (sp_pe), [pc] "+m" (sp_pc)
            : [ce] "m" (sp_ce), [cp] "m" (sp_cp), [ch] "m" (sp_chirp[0]),
              [os] "m" (sp_oseg), [oo] "m" (sp_ooff), "S" (sp_kq), "D" (sp_xs)
            : "ax", "bx", "cx", "dx", "memory", "cc");
    }
    a = (short) out[SP_FRAME / 8 - 1];      /* the filter has died away? */
    b = (short) out[SP_FRAME / 8 - 2];
    sp_quiet = a < 64 && a > -64 && b < 64 && b > -64;
    if (sp_quiet && !sp_ce)
        memset(sp_xs, 0, sizeof sp_xs);
}

/*
 * Speak LPC data through the DAC. The synthesizer runs at about half the
 * speed of speech on the ICON2's 80186, so a buffer starts playing once
 * enough of it is rendered that the rest will be ready before the DMA gets
 * there: frames cost about 10 (voiced), 4 (unvoiced) or 1 (silence) units,
 * and the time per unit is measured as it goes. There are two buffers, and
 * speak_data() returns while the last one plays: the next phrase is
 * rendered meanwhile, and starts when that one ends. sp_drain() (also
 * called at exit) waits for the end. Speech too long for one buffer is cut
 * at a silent frame if it has one, and starts late enough for all of it.
 */
static unsigned short __far *sp_buf2[2];
static int sp_nbuf;                         /* the buffer to fill next */

static void sp_drain(void)
{
    while (sp_left())
        ;
    sp_stop();
}

static void sp_soft(const unsigned char *p, int n)
{
    static unsigned short cum[SP_AHEAD + 1];    /* cost of the frames before each */
    static const unsigned char shift[8] = { 3, 3, 3, 2, 2, 1, 1, 0 };
    unsigned short __far *buf;
    struct sp_frame f, cur;
    unsigned frames, ahead, cut, done, at, b, total, j, save, lastp;
    int te, tp, tk[10], i, inh, voiced, playing, more = 1, lastsilent;
    long t0, el;

    if (!sp_buf2[0]) {
        sp_buf2[0] = fmemalloc((unsigned long) SP_CHUNK * SP_FRAME * 2);
        sp_buf2[1] = fmemalloc((unsigned long) SP_CHUNK * SP_FRAME * 2);
        if (!sp_buf2[0] || !sp_buf2[1])
            return;
        atexit(sp_drain);
    }
    sp_src = p;
    sp_len = n;
    sp_pos = 0;
    memset(&cur, 0, sizeof cur);
    memset(sp_xs, 0, sizeof sp_xs);
    sp_ce = sp_cp = sp_pe = 0;
    memset(sp_ck, 0, sizeof sp_ck);
    sp_olde = sp_oldp = sp_quiet = 1;
    while (more) {
        /* the frames to come, what each costs, and how many go in this buffer */
        save = sp_pos;
        lastp = cur.p;
        lastsilent = 1;
        cum[0] = 0;
        cut = 0;
        for (ahead = 0; ahead < SP_AHEAD && sp_next(&f); ahead++) {
            if (f.e)
                lastp = f.p;
            else if (ahead < SP_CHUNK)
                cut = ahead + 1;
            cum[ahead + 1] = cum[ahead] + (!f.e && lastsilent ? 1 : lastp ? 10 : 4);
            lastsilent = !f.e;
        }
        sp_pos = save;
        frames = ahead <= SP_CHUNK ? ahead : cut ? cut : SP_CHUNK;
        if (!frames)
            break;
        buf = sp_buf2[sp_nbuf];             /* the other one may still be playing */
        sp_nbuf ^= 1;
        total = frames * SP_FRAME;
        playing = 0;
        t0 = sp_ms();
        for (done = 0, at = 0; done < frames; done++) {
            if (!sp_next(&f)) {
                more = 0;
                break;
            }
            if (f.e && !f.rep)
                cur = f;
            else {
                cur.e = f.e;
                if (f.e)
                    cur.p = f.p;
            }
            if (!cur.e && sp_olde) {        /* silence goes on: stop the filter, */
                sp_quiet = 1;               /* whose rounding can hum for ever */
                memset(sp_xs, 0, sizeof sp_xs);
            }
            te = sp_energy[cur.e];          /* a silent frame keeps the pitch */
            tp = sp_pitch[cur.p];
            voiced = cur.p != 0;
            for (i = 0; i < 10; i++)
                tk[i] = (i < 4 || voiced) ? sp_k(i, cur.k[i]) : 0;
            /* no gliding between voiced and unvoiced, or out of silence */
            inh = (sp_oldp != !voiced) || (sp_olde && cur.e) || (sp_oldp && !cur.e);
            for (b = 0; b < 8; b++) {
                if (!inh || b == 7) {
                    int sh = inh ? 0 : shift[b];
                    sp_ce += (te - sp_ce) >> sh;
                    sp_cp += (tp - sp_cp) >> sh;
                    for (i = 0; i < 10; i++) {
                        sp_ck[i] += (tk[i] - sp_ck[i]) >> sh;
                        sp_kq[i] = sp_ck[i] << 6;
                    }
                }
                if (b == 7) {
                    sp_olde = cur.e == 0;
                    sp_oldp = !voiced;
                }
                sp_block(buf + at);
                at += SP_FRAME / 8;
            }
            if (playing || sp_left())       /* (the last buffer is still playing) */
                continue;
            /* start now if every later frame will be ready in time: frame j
             * is played from j * 25 ms on and rendered after (cum[j + 1] -
             * cum[done + 1]) units; a unit takes el / cum[done + 1] ms,
             * at least 6 until there is a fair measure, plus a tenth. The
             * last frames are the hardest to make, so look at them first. */
            el = sp_ms() - t0;
            if (el < 6L * cum[done + 1] && el < 300)
                el = 6L * cum[done + 1];
            el += el / 10 + 10;
            for (j = ahead - 1; j > done; j--)
                if ((long) (cum[j + 1] - cum[done + 1]) * el > ((long) j * 25 - 30) * cum[done + 1])
                    break;
            if (j <= done) {
                sp_play((unsigned) ((unsigned long) buf >> 16), total);
                playing = 1;
            }
        }
        if (!playing) {                     /* all rendered before it could start */
            while (sp_left())
                ;
            sp_play((unsigned) ((unsigned long) buf >> 16), at);
        }
    }
}
#endif

static inline int speech_present(void)
{
    return sp_chip() || sp_dac();
}

static inline void sp_wait(void)
{
    long guard;
    for (guard = 0; (sp_status() & 0x80) && guard < 500000L; guard++)
        ;
}

static inline void speak_data(const unsigned char *p, int n)
{
    int i = 0, j;

    if (!sp_chip()) {
        if (sp_dac())
            sp_soft(p, n);
        return;
    }
    sp_wait();                          /* let earlier speech finish */
    sp_write(0x60);                     /* Speak External */
    while (i < n && i < 16)
        sp_write(p[i++]);
    for (j = i; j < 9; j++)
        sp_write(0);                    /* short data: fill past half so it starts */
    while (i < n) {
        if (sp_status() & 0x40)         /* buffer low: 8 or fewer bytes left */
            for (j = 0; j < 8 && i < n; j++)
                sp_write(p[i++]);
    }
    sp_wait();
}
static unsigned char sp_buf[SPEECH_MAX];

static inline int speak_file(const char *path)
{
    int fd = open(path, O_RDONLY), n;

    if (fd < 0)
        return -1;
    n = read(fd, sp_buf, sizeof sp_buf);
    close(fd);
    if (n <= 0)
        return -1;
    speak_data(sp_buf, n);
    return 0;
}

/* The library's index, read once */
struct sp_entry {
    char name[12];
    unsigned short off, len;
};
static struct sp_entry sp_index[SPEECH_NAMES];
static int sp_count = -1;
static int sp_fd = -1;
static char sp_namebuf[13];

static inline int speech_count(void)
{
    unsigned char hdr[8];

    if (sp_count >= 0)
        return sp_count;
    sp_count = 0;
    sp_fd = open(SPEECH_LIB, O_RDONLY);
    if (sp_fd < 0 || read(sp_fd, hdr, 8) != 8 || memcmp(hdr, "ICSP", 4))
        return 0;
    sp_count = hdr[4] | hdr[5] << 8;
    if (sp_count > SPEECH_NAMES)
        sp_count = SPEECH_NAMES;
    if (read(sp_fd, sp_index, sp_count * sizeof(struct sp_entry)) != (int)(sp_count * sizeof(struct sp_entry)))
        sp_count = 0;
    return sp_count;
}

static inline const char *speech_name(int i)
{
    memcpy(sp_namebuf, sp_index[i].name, 12);
    sp_namebuf[12] = 0;
    return sp_namebuf;
}

/* read a phrase into sp_buf: its length, or -1 if there is none */
static int speech_read(const char *name)
{
    int i, n = speech_count();

    for (i = 0; i < n; i++) {
        if (strncmp(sp_index[i].name, name, 12) == 0 && (strlen(name) >= 12 || !sp_index[i].name[strlen(name)])) {
            unsigned len = sp_index[i].len;
            if (len > SPEECH_MAX)
                len = SPEECH_MAX;
            if (lseek(sp_fd, (long) sp_index[i].off, SEEK_SET) < 0 || read(sp_fd, sp_buf, len) != (int) len)
                return -1;
            return len;
        }
    }
    return -1;
}

static inline int speak_word(const char *name)
{
    int len = speech_read(name);

    if (len < 0)
        return -1;
    speak_data(sp_buf, len);
    return 0;
}

#ifndef SPEECH_HOST
/* a bitstream made of several */
static unsigned char sp_join[1536];
static unsigned sp_jpos;                    /* in bits */

static void sp_jput(int bit)
{
    if (!(sp_jpos & 7))
        sp_join[sp_jpos >> 3] = 0;
    if (bit)
        sp_join[sp_jpos >> 3] |= 1 << (sp_jpos & 7);
    sp_jpos++;
}

static void sp_jspeak(void)
{
    int i;

    if (!sp_jpos)
        return;
    for (i = 0; i < 4; i++)
        sp_jput(1);                         /* the stop frame */
    sp_soft(sp_join, (sp_jpos + 7) >> 3);
    sp_jpos = 0;
}
#endif

/*
 * Spell a word out. The chip is given a letter at a time. The software voice
 * renders more slowly than it speaks, so it would pause before each letter:
 * it gets the whole word as one bitstream, and waits once, before the first.
 */
static inline void speak_letters(const char *w)
{
    char c[2];
#ifndef SPEECH_HOST
    int joined = !sp_chip() && sp_dac();
#endif

    c[1] = 0;
    for (; *w; w++) {
        c[0] = *w >= 'A' && *w <= 'Z' ? *w + 32 : *w;
        if (!(c[0] >= 'a' && c[0] <= 'z') && !(c[0] >= '0' && c[0] <= '9'))
            continue;
#ifndef SPEECH_HOST
        if (joined) {
            int len = speech_read(c);
            unsigned end, i;
            struct sp_frame f;

            if (len < 0)
                continue;
            sp_src = sp_buf;
            sp_len = len;
            sp_pos = 0;
            while (sp_next(&f))
                ;
            end = sp_pos - 4;               /* without its stop frame */
            if (((sp_jpos + end + 4 * SP_GAP + 4) >> 3) + 1 > sizeof sp_join)
                sp_jspeak();
            if (sp_jpos)
                for (i = 0; i < 4 * SP_GAP; i++)
                    sp_jput(0);             /* silent frames */
            for (i = 0; i < end; i++)
                sp_jput(sp_buf[i >> 3] >> (i & 7) & 1);
            continue;
        }
#endif
        speak_word(c);
    }
#ifndef SPEECH_HOST
    sp_jspeak();
#endif
}

#endif
