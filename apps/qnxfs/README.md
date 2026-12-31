# qnxfs: the ICON's QNX diskettes from ELKS (and from a PC)

`qnxfs` reads and writes the QNX 2 file system that the ICON's own system
software (release 4.10, QNX 2.05b) puts on diskettes, so files can move between
a real ICON running QNX and ELKS. It is an ordinary program, not a kernel file
system: ELKS itself is unchanged. The same source builds for ELKS
(`/bin/qnxfs` on every disk) and for Linux or WSL on a PC, for diskette images.

```
qnxfs ls [-l] DEV [PATH]                 list a folder (default /)
qnxfs cat DEV PATH                       print a text file
qnxfs get [-t] [-r] DEV PATH [LOCAL]     copy a file out (-r: a whole folder)
qnxfs put [-t] [-x] [-f] DEV LOCAL [PATH]  copy a file in
qnxfs mkdir DEV PATH                     make a folder
qnxfs rm DEV PATH                        delete a file or an empty folder
qnxfs df DEV                             free space
qnxfs check DEV                          check every file against the bitmap
qnxfs dinit DEV [KB]                     make an empty QNX diskette (default 640 KB)
```

`DEV` is `/dev/fd0` on the ICON, or an image file. A hard-disk image (such as a
copy of a real ICON disk) works too: its first QNX partition is used, `-p N`
picks another.

- `-t` converts text: QNX ends lines with RS (`0x1E`), ELKS and Linux with LF
  (CR LF from a PC becomes RS too). `cat` always converts.
- `-x` makes a copied program runnable on the ICON (QNX's `e` permission).
- `-f` replaces a file that is already there.
- Paths are QNX's: `/notes`, `/class/story`. A drive prefix such as `2:/x` or
  `[1]2:/x` is accepted and ignored.
- `put` into a folder keeps the local file's name: `qnxfs put /dev/fd0 story /class`.

## Examples

On the fileserver, with a diskette from QNX in the LEXICON's drive:

```
# qnxfs ls -l /dev/fd0
     160 1991-10-29 13:09 255.255 r---- r---- r---- bitmap
      24 1994-12-12 01:22 255.255 rwa-m r---- r---- notes.txt
         1994-12-12 01:26 255.255 r-c-m r---- r---- class/
# qnxfs cat /dev/fd0 /notes.txt
# qnxfs get -t /dev/fd0 /notes.txt /root/notes.txt
# qnxfs get -r /dev/fd0 /class /root/class
# qnxfs put -t /dev/fd0 /root/story.txt /class
# qnxfs check /dev/fd0
```

A workstation can do the same: its `/dev/fd0` is the LEXICON's drive, shared
one machine at a time (see `../../os/iconbios/README.md`), at about 9 KB/s
reading and 5 KB/s writing.

A write-protected diskette can be read; for `put`, `mkdir`, `rm` and `dinit`
qnxfs says `/dev/fd0: write-protected, so nothing was changed`. icon-emu opens
IMD and A2R images that way.

On the ICON's QNX the diskette is drive 2: `ls 2:/`, `cat 2:/notes.txt`,
`copy 2:/class/story 1:/user/alice/story`. QNX's `chkfsys 2` checks it.

On a PC (in WSL or Linux), for a diskette image:

```
gcc -O2 -o qnxfs qnxfs.c
./qnxfs dinit blank.img            # a new, empty 640 KB QNX diskette
./qnxfs put -t blank.img notes.txt
./qnxfs ls -l blank.img
```

## The format

Worked out from a real ICON hard disk (release 4.10.05) and a diskette that
QNX's `dinit 2` made, and checked against QNX itself: every file of the real
disk reads back identically, and QNX 2.05b's `chkfsys 2` finds the diskettes
`qnxfs` writes clean ("Rebuilt bitmap agrees with existing bitmap"). The
comment at the top of `qnxfs.c` has the field layout. In short:

- **Diskette:** 640 KB, 80 tracks x 2 sides x 8 sectors of 512 bytes, numbered
  from 1. No boot sector: the file system starts at the first sector, block 1.
  `qnxfs` takes any QNX volume size (the bitmap says how big it is).
- **Block 1** is a tiny folder: the volume's date and the root folder's entry.
  **Block 2** starts the **bitmap** (one bit per block, 1 = in use; a 640 KB
  diskette needs 160 bytes, so one block). **Block 3** starts the root folder,
  whose first entry is the file `bitmap` itself.
- **Files** are chains of **extents**: runs of up to 128 contiguous blocks. The
  first block of each extent begins with a 16-byte header (previous extent,
  next extent, bytes in this extent, blocks in it minus one); the data follows.
  A file's size is the sum of its extents' byte counts, so there is no size in
  the folder entry.
- **Folders** are files of 48-byte entries after a 4-byte pointer back to the
  folder's own entry. An entry holds a status byte (0x40 in use, 0x10 changed
  since backup, 0 deleted), first and last extent, blocks used, number of
  extents, owner (group.member), permissions for group, other and owner (the
  owner byte's 0x20 bit marks a folder), the date and a name of up to 16
  characters (`A-Z a-z 0-9 _ . $`).
- **Dates** are two 16-bit words: `(year-1980)<<12 | month<<8 | day<<1 | pm`,
  then the seconds since midnight or noon. Four bits of year only reach 1995,
  which is why icon-emu's clock (and so ELKS's) says 1994.
- **Text** files end lines with RS, `0x1E`.

## Limits

- New files and folders belong to the superuser (255.255), with the
  permissions QNX gives root's files: owner `rwa-m` (`rc-m` for a folder),
  group and others `r`. QNX's `chattr` changes them.
- Dates past 1995 are stored as 1994 (QNX 2 can't hold them).
- `-t` converts line ends only. Accented letters (Telidon codes on the ICON)
  and the underline codes stay as they are; icon-emu's own Files panel and
  `icon-cli disk ... --text` decode those.
- No rename, `chattr` or recursive `put`; `rm` removes only empty folders and,
  like QNX, leaves a deleted entry behind (its slot is reused by the next file).
- Under ELKS the bitmap must fit in memory: volumes up to 128 MB. Every ICON
  diskette and every 32 MB QNX partition qualify.
- Bad blocks: `qnxfs` only uses blocks the bitmap marks free, as QNX does.
- Only the LEXICON's drive can hold a diskette in icon-emu: a standalone ICON2
  has none.

## Test

`test-qnxfs.ps1` makes a diskette on the PC, then reads and writes it under
ELKS on a headless fileserver and a workstation, and checks the result on the
PC:

```powershell
.\test-qnxfs.ps1 -Disk ..\..\disks\work\qnxfs\LEXICON-ELKS-fileserver.img -Out after.img
```

To check `after.img` in real QNX, boot a copy of an ICON system disk headless
(`icon-cli serve --hd copy.img`), `icon-ci floppy after.img`, log in and run
`chkfsys 2`.
