/*
 * sndtest - check the speaker driver without listening: start a tone and
 * count how often the speaker bit (PPI A port C bit 3, read at F985)
 * changes in about a second. A tone of F Hz should give about 2F changes.
 *
 *   sndtest [Hz]        (add any second argument for register dumps)
 *
 * The count is only reliable up to about 500 Hz: the sampling loop asks the
 * kernel for the time on every pass, which is slower than faster tones.
 */
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include <time.h>
#include <sys/time.h>
#include "icon-sound.h"

static unsigned char inb_port(unsigned port)
{
    unsigned short v;               /* 16-bit: a char may be given AH */
    asm volatile ("inb %%dx,%%al" : "=a" (v) : "d" (port));
    return v & 0xFF;
}

static long now_ms(void)
{
    struct timeval tv;
    gettimeofday(&tv, NULL);
    return (tv.tv_sec % 1000L) * 1000L + tv.tv_usec / 1000L;
}

static long count_edges(long ms)
{
    long end = now_ms() + ms;
    unsigned char last = inb_port(0xF985) & 8;
    long edges = 0;

    while (now_ms() < end) {
        unsigned char b = inb_port(0xF985) & 8;
        if (b != last) {
            edges++;
            last = b;
        }
    }
    return edges;
}

int main(int argc, char **argv)
{
    unsigned hz = argc > 1 ? (unsigned) atoi(argv[1]) : 440;
    long quiet, playing;

    sound_open();
    if (argc > 2) {     /* diagnostics */
        unsigned a, b, c, i;
        asm volatile ("movw $0xF987,%%dx; movb $7,%%al; outb %%al,%%dx" ::: "ax", "dx");
        a = inb_port(0xF985);
        asm volatile ("movw $0xF987,%%dx; movb $6,%%al; outb %%al,%%dx" ::: "ax", "dx");
        b = inb_port(0xF985);
        printf("PC with speaker on %02x, off %02x\n", a, b);
        {
            int r = ioctl(sound_fd, KIOCSOUND, (unsigned)(1193181L / hz));
            printf("fd %d ioctl KIOCSOUND -> %d\n", sound_fd, r);
        }
        for (i = 0; i < 3; i++) {
            asm volatile ("movw $0xFF58,%%dx; inw %%dx,%%ax" : "=a" (c) :: "dx");
            printf("T1 count %u ", c);
            asm volatile ("movw $0xFF5E,%%dx; inw %%dx,%%ax" : "=a" (c) :: "dx");
            printf("ctrl %04x ", c);
            asm volatile ("movw $0xFF5A,%%dx; inw %%dx,%%ax" : "=a" (c) :: "dx");
            printf("max %u ", c);
            asm volatile ("movw $0xFF28,%%dx; inw %%dx,%%ax" : "=a" (c) :: "dx");
            printf("imask %04x ", c);
            asm volatile ("movw $0xFF32,%%dx; inw %%dx,%%ax" : "=a" (c) :: "dx");
            printf("tcucon %04x ", c);
            asm volatile ("movw $0xFF2C,%%dx; inw %%dx,%%ax" : "=a" (c) :: "dx");
            printf("insv %04x ", c);
            asm volatile ("movw $0xFF30,%%dx; inw %%dx,%%ax" : "=a" (c) :: "dx");
            printf("intsts %04x\n", c);
        }
        {
            unsigned __far *v = (unsigned __far *) 0x48L;
            printf("vector 12h = %04x:%04x\n", v[1], v[0]);
        }
        nosound();
    }
    quiet = count_edges(500);
    tone(hz);
    playing = count_edges(1000);
    nosound();
    printf("silent 0.5 s: %ld changes; %u Hz for 1 s: %ld changes (expect about %u)\n",
           quiet, hz, playing, 2 * hz);
    return 0;
}
