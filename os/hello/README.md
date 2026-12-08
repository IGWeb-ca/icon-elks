# Hello, ICON (bare metal)

A 653-byte 80186 program that the ICON's Rel 2.11 boot ROM loads straight from
a LEXICON hard disk. It clears the screen, prints a banner with the ROM's own
font, and echoes what you type. There is no QNX on the disk at all.

## Build and run

```powershell
.\make-disk.ps1                     # nasm -> hello.bin -> ..\..\disks\work\hello-10mb.img
```

Then either open `disks\work\hello-10mb.img` as the fileserver's hard disk in
the ICON Emulator app and power the fileserver on, or run it headless:

```powershell
$t = '..\..\tools\icon-cli'
Start-Process "$t\icon-cli.exe" 'serve','--socket',"$env:TEMP\ic.sock",'--hd','..\..\disks\work\hello-10mb.img' -WindowStyle Hidden
& "$t\icon-ci.exe" --socket "$env:TEMP\ic.sock" power 0 --no-wait
& "$t\icon-ci.exe" --socket "$env:TEMP\ic.sock" idle 28      # ROM self-test takes ~25 s
& "$t\icon-ci.exe" --socket "$env:TEMP\ic.sock" type 0 'hello\r'
& "$t\icon-ci.exe" --socket "$env:TEMP\ic.sock" screen 0
& "$t\icon-ci.exe" --socket "$env:TEMP\ic.sock" quit
```

## What we learned (verified in the emulator, 2026-12-07)

- Boot: the ROM reads block 1 (the drive record), loads `[+04]` blocks from
  1-based block `[+02]` to 7000:0000, needs `E8` (CALL) at byte 0 whose target
  is `58` (POP AX), and far-calls it with DS = SS = 7000. Up to 16 blocks fit
  in the loader area, so 8 KB of first-stage code.
- Screen: 640x240, 1 bit per pixel, 80 bytes a line, top line first, LSB =
  leftmost pixel. Page 1 is at 3ABA0, 5ABA0 or 7ABA0 depending on the memory
  option, so we draw to all three. `out F983,F7h` selects that mode.
  Palette: F900 = background, F906 = foreground, IBGR nibbles (4 = dark blue).
- Font: in the Rel 2.11 ROM the 8x10 font is at **file 0x3019** (F800:3019),
  10 bytes per character from 0x20, bottom scan line first. icon-emu's
  docs/input_video.md says 0x2CF4, which is wrong for this ROM image.
- Timer: 80186 timer 0 at FF50/FF52/FF56 with control E001h, unmasked in
  FF32 (TCUCON) and FF28 (IMASK) bit 0, interrupt type 8, EOI `out FF22,8`.
  It counts at CPU/4 = 1.7898 MHz, so 17898 gives 100 Hz. The "up N s" counter
  in the top-right corner runs off it; checked against emulated time.
- Keyboard: poll F981 bit 7; `in F920`, NOT it = key number (bit 7 = release);
  write F920 to acknowledge. Key numbers are in docs/input_video.md §2.4.
