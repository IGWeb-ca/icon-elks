/*
 * icon-sound.h - tones on the ICON speaker from ELKS programs.
 *
 * The kernel plays a square wave in the background (KIOCSOUND on the
 * console), so a program starts a tone, does whatever it likes, and stops
 * it. Include this file and call:
 *
 *   sound_open()              once; 0 on success
 *   tone(hz)                  start a tone (0 stops)
 *   nosound()                 stop
 *   beep(hz, ms)              play a tone for ms milliseconds, then stop
 *   note_hz(name, octave)     frequency of a note: name "C", "C#", "Db" ... "B"
 *
 * Frequencies from about 30 Hz to 4500 Hz work.
 */
#ifndef ICON_SOUND_H
#define ICON_SOUND_H

#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linuxmt/kd.h>

static int sound_fd = -1;

static inline int sound_open(void)
{
    if (sound_fd < 0)
        sound_fd = open("/dev/tty", O_RDONLY);
    if (sound_fd < 0)
        sound_fd = 0;
    return 0;
}

static inline void tone(unsigned hz)
{
    unsigned period = 0;

    sound_open();
    if (hz >= 20)
        period = (unsigned)(1193181L / hz);   /* PC timer period, as KIOCSOUND takes */
    ioctl(sound_fd, KIOCSOUND, period);
}

static inline void nosound(void)
{
    tone(0);
}

static inline void beep(unsigned hz, unsigned ms)
{
    tone(hz);
    usleep((unsigned long) ms * 1000UL);
    nosound();
}

/* Equal temperament, A4 = 440 Hz. Octave 4 is the one with middle C. */
static inline unsigned note_hz(const char *name, int octave)
{
    /* C4..B4, Hz x 100 */
    static const long base[12] = {
        26163, 27718, 29366, 31113, 32963, 34923,
        36999, 39200, 41530, 44000, 46616, 49388
    };
    static const char letters[] = "C.D.EF.G.A.B";
    int i, n = -1;
    long f;

    for (i = 0; i < 12; i++)
        if (letters[i] == (name[0] & ~0x20))
            n = i;
    if (n < 0)
        return 0;
    if (name[1] == '#')
        n++;
    else if (name[1] == 'b')
        n--;
    if (n < 0) { n += 12; octave--; }
    if (n > 11) { n -= 12; octave++; }
    f = base[n];
    while (octave > 4) { f *= 2; octave--; }
    while (octave < 4) { f /= 2; octave++; }
    return (unsigned)((f + 50) / 100);
}

#endif
