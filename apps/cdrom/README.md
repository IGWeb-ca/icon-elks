# CD-ROMs on the ICON2

An ICON2 with the **I/O card** has a SCSI bus, and icon-emu can put a CD-ROM
drive on it holding any ISO 9660 image. ELKS reads it:

- The network ICON BIOS finds the drive when the workstation starts and makes
  it hard disk 81h (see `os/iconbios/README.md`). ELKS sees it as `/dev/hdb`,
  also called `/dev/cdrom`.
- ELKS has an ISO 9660 file system of our own (`elks/fs/isofs`, in
  `os/elks-icon/icon.patch`), read only. It shows plain ISO names in lower
  case without the `;1`, and Rock Ridge names and permissions when the disc has
  them (any disc made on Linux or with `mkiso.py`).
- A workstation that has a disc in its drive mounts it on `/mnt/cd` as it
  starts ("CD-ROM: its disc is on /mnt/cd").

![A sample CD on an ICON2 workstation](cdrom-on-icon2.png)

```
ls /mnt/cd                         what is on the disc
cat /mnt/cd/readme.txt
/mnt/cd/programs/hello             programs run straight from the disc
umount /mnt/cd                     before taking the disc out
mount /dev/cdrom /mnt/cd           and after putting one in (-t iso9660 to be explicit)
```

Reading runs at about 48 KB/s in the emulator, quick enough to `play` long WAV
files straight from the disc (`play /mnt/cd/sound.wav`, see `apps/sound`). Writing to the disc fails, as
it would on a real CD.

## Which machines

Only an **ICON2 workstation with the I/O card**, booted from the ELKS
fileserver. The I/O card is the ICON2's only expansion card that has SCSI, and
an ICON2 has one card at a time; the standalone ICON2 has the Disk card (for
its hard disk), so it can't have a CD-ROM drive. ICONs and other ICON2s simply
have no `/dev/cdrom` (mounting it says "No such device or address").

## In icon-emu

icon-emu's desktop app (2.4.0 at the time of writing) can give an ICON2 workstation the I/O card
(its NVRAM's Expansion card setting), but has no way yet to put a disc
in its drive. The disc goes in through the headless emulator:

```
icon-ci icon2 0 on 24 io C:\path\to\disc.iso
```

`test-cdrom.ps1` does all of it: it starts the fileserver and an ICON2
workstation with a disc, logs in, types commands and saves the screen.

```
.\test-cdrom.ps1                                        the sample disc, ls -l /mnt/cd
.\test-cdrom.ps1 -Iso my.iso -Type 'ls /mnt/cd','cat /mnt/cd/readme.txt'
```

## Making a disc

`mkiso.py` makes an ISO 9660 image, with Rock Ridge names, from a folder. It
needs only Python 3 (in WSL on this PC):

```
wsl python3 mkiso.py -V MYDISC my.iso myfolder
```

`--plain` leaves Rock Ridge out. Files keep their permissions, so programs
compiled with `apps/tools/icon-cc.sh` stay runnable. `make-sample.sh` builds
`disks/work/cdrom/ELKS-sample-cd.iso`: a readme, the NAPLPS pictures (try
`napview /mnt/cd/pictures/*.nap`) and `hello`.

## Limits

- One CD mounted at a time (the ICON2 has one drive).
- Discs with Joliet names only show their ISO names; multi-extent files
  (over 4 GB) and Rock Ridge symbolic links are not handled.
- The disc's size is read when the workstation starts; a disc changed later
  in a real drive needs a restart.
