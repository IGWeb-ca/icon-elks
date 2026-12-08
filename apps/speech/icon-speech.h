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
 *   speech_present()           1 if this machine has the chip (workstations)
 *   speak_data(buf, n)         speak LPC bytes; returns when done
 *   speak_file(path)           speak a file holding one LPC bitstream
 *   speak_word(name)           speak a phrase from /lib/speech.dat; -1 if none
 *   speech_count()             phrases in the library
 *   speech_name(i)             the i-th phrase's name
 *
 * Fileservers have no speech chip: speech_present() is 0 and speaking
 * returns at once.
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

static inline int speech_present(void)
{
    unsigned char s = sp_status();
    return s != 0xFF && (s & 0x1F) == 0;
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

    if (!speech_present())
        return;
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

static inline int speak_word(const char *name)
{
    int i, n = speech_count();

    for (i = 0; i < n; i++) {
        if (strncmp(sp_index[i].name, name, 12) == 0 && (strlen(name) >= 12 || !sp_index[i].name[strlen(name)])) {
            unsigned len = sp_index[i].len;
            if (len > SPEECH_MAX)
                len = SPEECH_MAX;
            if (lseek(sp_fd, (long) sp_index[i].off, SEEK_SET) < 0 || read(sp_fd, sp_buf, len) != (int) len)
                return -1;
            speak_data(sp_buf, len);
            return 0;
        }
    }
    return -1;
}

#endif
