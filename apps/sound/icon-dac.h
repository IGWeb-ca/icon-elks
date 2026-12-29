/*
 * icon-dac.h - sampled sound on the ICON2.
 *
 * The ICON2 has a 16-bit sound DAC (port F7E8) that the 80186's DMA channel 0
 * feeds from memory, one word at each tick of a sample clock. The ICON has
 * only its one-bit speaker: dac_present() is 0 there.
 *
 *   dac_present()          1 on an ICON2
 *   dac_busy()             1 while a buffer plays (this program's or another's)
 *   dac_rate(hz)           set the sample clock; returns the rate it really
 *                          has, or 0 if it can't
 *   dac_play(seg, words)   play `words` signed 16-bit samples (1 to 65535) from
 *                          segment seg and return at once. If the last buffer
 *                          has just ended this one follows it without a gap.
 *   dac_left()             samples of this buffer not played yet
 *   dac_stop()             silence. Call it before the program ends, also on
 *                          Ctrl-C: the DMA would read the memory after ELKS
 *                          has given it to somebody else.
 *
 * Buffers must come from fmemalloc(), so that they start on a paragraph and
 * stay where they are. apps/speech/icon-speech.h drives the same DAC itself.
 */
#ifndef ICON_DAC_H
#define ICON_DAC_H

#define DAC_CTL     0xF7E0              /* bit 0: the sample clock on */
#define DAC_PRE     0xF7E2              /* 20 MHz is divided by this + 1 */
#define DAC_PERIOD  0xF7E4              /* and by this + 1 */
#define DAC_FILTER  0xF7E6              /* 200 kHz / this + 1: the output filter */
#define DAC_DATA    0xF7E8
#define DAC_DMA     0xFFC0              /* 80186 DMA channel 0 */

/* (ports take 16-bit variables: with a char, ia16-elf-gcc may pick AH) */
static inline void dac_outw(unsigned port, unsigned v)
{
    asm volatile ("outw %%ax,%%dx" : : "a" (v), "d" (port));
}

static inline void dac_outb(unsigned port, unsigned short v)
{
    asm volatile ("outb %%al,%%dx" : : "a" (v), "d" (port));
}

static inline unsigned dac_inw(unsigned port)
{
    unsigned v;
    asm volatile ("inw %%dx,%%ax" : "=a" (v) : "d" (port));
    return v;
}

/* the ICON BIOS: INT 10h AX=4003h gives CX = 'IC', and DX = 1 on an ICON2 */
static int dac_present(void)
{
    unsigned ax = 0x4003, bx = 0, cx = 0, dx = 0;

    asm volatile ("push %%es\n\tpush %%bp\n\tint $0x10\n\tpop %%bp\n\tpop %%es"
                  : "+a" (ax), "+b" (bx), "+c" (cx), "+d" (dx) : : "si", "di", "memory", "cc");
    return cx == ('C' << 8 | 'I') && dx == 1;
}

static inline unsigned dac_left(void)
{
    return dac_inw(DAC_DMA + 8);
}

static inline int dac_busy(void)
{
    return (dac_inw(DAC_DMA + 10) & 2) != 0;    /* started, and not at its end */
}

static unsigned dac_rate(unsigned hz)
{
    unsigned total, a, b, d, best = 0xFFFF, ba = 0, bb = 0;

    if (hz < 2000 || hz > 48000U)
        return 0;
    total = (20000000L + hz / 2) / hz;          /* 417 to 10000 */
    b = (total + 10) / 20;                      /* 1 MHz first, as release 5.00 does */
    d = b * 20 > total ? b * 20 - total : total - b * 20;
    if (b <= 256 && d <= total / 400) {
        ba = 20;
        bb = b;
    } else
        for (a = 2; a <= 256; a++) {            /* else the nearest there is */
            b = (total + a / 2) / a;
            if (b < 1 || b > 256)
                continue;
            d = a * b > total ? a * b - total : total - a * b;
            if (d < best) {
                best = d;
                ba = a;
                bb = b;
            }
        }
    dac_outb(DAC_PRE, ba - 1);
    dac_outb(DAC_PERIOD, bb - 1);
    a = 400000L / hz;                           /* filter at half the rate */
    dac_outb(DAC_FILTER, a > 256 ? 255 : a - 1);
    return 20000000L / ((long) ba * bb);
}

static void dac_play(unsigned seg, unsigned words)
{
    dac_outw(DAC_DMA + 0, seg << 4);            /* source: 20 bits */
    dac_outw(DAC_DMA + 2, seg >> 12);
    dac_outw(DAC_DMA + 4, DAC_DATA);
    dac_outw(DAC_DMA + 6, 0);
    dac_outw(DAC_DMA + 8, words);
    /* words, memory (incrementing) to an I/O port, at the port's request,
     * stop at the end, no interrupt; start */
    dac_outw(DAC_DMA + 10, 0x76A7);
    dac_outb(DAC_CTL, 1);
}

static void dac_stop(void)
{
    dac_outb(DAC_CTL, 0);
    dac_outw(DAC_DMA + 10, 4);                  /* (bit 2: change the start bit) */
}

#endif
