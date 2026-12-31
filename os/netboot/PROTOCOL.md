# ICONNET boot and disk protocol (ELKS edition)

Two protocols share the ARCNET (COM9026) between the fileserver's `netbootd`
and a workstation. Multi-byte fields are little-endian. "Data" is what follows
the COM9026 packet header (SID, DID, count bytes).

## 1. The ICON ROM's network boot (Rel 2.11)

Read from the ROM's loader (file 3A60-3EE7). A workstation whose NVRAM
enables the network loader sends, as a short packet to its NVRAM server node:

    FF FF 00 03 nn 00 's' 'e' 'g' type        (nn = 5, +1 per retry; type = NVRAM boot file)

The server answers with short packets (at most 253 data bytes), any order,
addressed to the workstation (netbootd) or broadcast (QNX's bootsnd):

| Data offset | Field |
|---|---|
| 0-5 | FF FF FF FF FF FF |
| 6, 7 | 'b' 'b' |
| 8 | type (must equal the request's) |
| 9 | u16 block number, from 0 |
| 11 | u16 1 = last block, else 0 |
| 13, 15 | u16 load segment, offset for this block's payload |
| 17 | u16 payload length (at most 224) |
| 19, 21 | u16 entry IP, CS |
| 23, 25 | u16 BX, ES handed to the entry point |
| 27 | u16 0 |
| 29 | payload |

- The ROM checks the sender is its server, keeps a bitmap of blocks (at most
  800), and when every block up to the last has arrived it stores the server's
  node at ES:BX+48h and far-jumps to CS:IP.
- The ROM's loader keeps its variables at **7000:0000**, so nothing may be
  loaded there. netbootd loads at 0060:0000; the network ICON BIOS moves
  itself to 7000:0000.
- About 9 s with no accepted block makes the ROM ask again (3 times), then it
  reports `fc : loading aborted due to an incomplete boot broadcast`.

netbootd sends `/boot/ws_boot.<type>` if it exists, else `/boot/ws_boot`. The
file is a network ICON BIOS (`nasm -DNET`); its header gives the entry offset
(file +11) and the BX value (file +13).

An ICON2 ROM uses the same protocol, with boot type 16; it passes the server
node in AL (the BIOS uses it from there), and its network RAM is at F7800h, one
byte per address (the ICON's is every other byte).

## 2. Disk requests (network ICON BIOS -> netbootd)

Each request is answered by one reply, addressed back to the sender. Requests
and replies under 254 bytes are short packets; those with 256 data bytes are
long packets (268 bytes).

| Offset | Field |
|---|---|
| 0, 1 | 'I' 'N' |
| 2 | op: 1 INFO, 2 READ, 3 WRITE, 4 PRINT, 5 DISKETTE, 6 MSG, 7 FS (reply: op OR 80h) |
| 3 | status in the reply: 0 ok, 01 bad op, 03 write failed, 04 no such sector, 07 another machine has the diskette drive, 08 no diskette, 10 read failed |
| 4 | sequence number (the reply echoes it) |
| 5 | BIOS drive: 00h = A:, 80h = C: |
| 6 | u32 sector (LBA, 512 bytes) |
| 10 | half: 0 = bytes 0-255, 1 = bytes 256-511 |
| 11 | 0 |
| 12 | 256 data bytes (WRITE request, READ reply) |

INFO reply data, from offset 12:

| Offset | Field |
|---|---|
| 12 | drive A: (12 bytes): u32 0, u32 sectors, u16 cylinders, u8 heads, u8 sectors per track (all 0: no drive) |
| 24 | drive C: (12 bytes), the same |
| 36 | boot drive (00h or 80h) |
| 37 | date and time, BCD: century, year, month, day, hours, minutes, seconds |

The workstation BIOS answers INT 1Ah 02h and 04h from that date and time (plus
its ticks since), and ELKS's `clock -s` reads them there, so workstations,
which have no clock of their own, show the fileserver's time. (icon-emu runs
the fileserver's clock in 1994, for QNX 2, so the year shows as 1994.)

The workstation's drives are kept on the fileserver, for each drive x (`fd` =
A:, `hd` = C:) in one of two ways:

- **Shared:** the disk is `/ws/default/x.img`, the same for every workstation
  and never written, with this workstation's changes in `/ws/<node>/x.own`.
  netbootd makes that file the first time the node asks.
- **Its own:** if `/ws/<node>/x.img` exists, that ordinary disk image is the
  drive.

`x.own` has these parts. Parts of it that were never written are holes, which
take no room on the fileserver:

| Offset | Part |
|---|---|
| 0 | the disk, each KB at its own place, if this workstation has written to it |
| sectors x 512 | the map: a bit for each KB (bit 0 of byte 0 first), 1 = read it from here, 0 = from the shared image |
| + (sectors + 15) / 16 | 'OWN1', u32 sectors and u32 modification time of the shared image. If they don't match, netbootd doesn't serve the drive, because the two would not fit together |

The shared images can be 4 MB together, because netbootd keeps the maps in
memory. It also keeps the KB each workstation read last, since a workstation
asks for a KB in four parts. This memory is allocated as workstations start,
about 1.5 KB for each.

A workstation's ROM gives up (`fa : loading aborted due to a network failure`)
if the server doesn't accept its boot request within about 5 seconds, so
netbootd must never leave the network unattended for long. It must also let
everyone in: when its receiver is free, a waiting node that is early in the
order always goes first. So it works in rounds: it receives everything that is
waiting, at most one request from each node, and then answers them all. A node
that waits for its answer sends nothing more, so the others get their chance.

PRINT adds to the workstation's print job, or completes it:

| Offset | Field |
|---|---|
| 5 | 0 = data, 1 = the job is complete |
| 6 | u32: data: where in the job it goes (0 starts a new job); complete: the job's length |
| 10 | u16: data: how many of the 256 bytes count (1-256) |
| 12 | 256 data bytes (data only) |

Status in the reply: 0 ok, 01 bad request, 03 no room on the fileserver, 04
cannot write in `/var/spool`, 05 no such job, or its length is wrong. A
netbootd without PRINT answers 01. The job is kept in `/var/spool/ws<node>.tmp`
until it is complete, then it goes in lpd's queue (see `apps/printer`) and lpd
is started. INFO, the first request of a workstation that starts, discards an
unfinished job. If the answer to "complete" is lost, the repeat gets 0 again
and the job is not queued twice.

DISKETTE takes the fileserver's diskette drive for this workstation (offset 5 =
1), or gives it back (0). It is for a node whose drive A: is "no drive" in the
INFO reply. While the node has the drive, READ and WRITE of drive 00h go to the
diskette. Without it they get 07. The reply to "take" has the geometry of the
diskette from offset 12, in the format of INFO's drive A:, but its first byte
(the base, which is not used) is 1 if the diskette is write-protected. INFO gives the drive
back as well, and so does `netbootd -u` on the fileserver. netbootd opens
`/dev/fd0` with O_EXCL, which in this ELKS keeps the fileserver itself off it.

In the workstation, ELKS asks for this with INT 13h AH=60h (take) and 61h (give
back), DL=0: CF and AH = B3h if another machine has the drive, 80h if there is
no diskette. Other BIOSes answer AH=01h, which ELKS ignores.

Retries: the BIOS waits 1 s for its packet to be accepted and 2 s for the
reply, and tries 8 times. A repeat (the same sequence number) is safe: most
requests do the same again, and those that can't, such as sending a message, get
their first answer again.

MSG carries the all-points bulletins and `who net` (`apps/net`). Offset 5 is
the sub-request; the reply's offset 5 is the asking node. Data are at offset 12.
A netbootd without MSG answers 01.

| Sub | Request | Reply |
|---|---|---|
| 0 CHECK | u16 at 6: the last bulletin this shell showed; data: its tty (8 bytes) | Offset 8 bit 0: there is a later one, the next of those kept (the last 8): its number is at 6, and offset 12 holds it (`struct apb`: u16 number, hour, minute, 64 bytes of text). Else u16 at 6: the latest bulletin's number (0: none). Bit 1: offset 9 is a count (at most 2) of messages for this shell from `apb -n`/`-u`, from offset 80 (`struct apb_note`: hour, minute, sender's node, sender (10), text (64)); any more come with the next CHECK. The shell asks again until offset 8 is 0 |
| 1 SEND | u16 at 6: the node it is for (0: any); data: the text, the user it is for ("": any) and the sender, each ended by a 0 (text at most 63 characters). With neither node nor user it is a bulletin for everyone | status 01: too long, 02: nobody it is for is logged in, 03: could not write `/var/apb` |
| 2 LOGIN | data: tty (8 bytes), user (10 bytes) | u16 at 6: the latest bulletin's number, which counts as seen |
| 3 LOGOUT | data: tty (8 bytes) | |
| 4 WHO | u16 at 6: the first line wanted | offset 6: lines in this reply, offset 7: 1 if there are more; data: 24 bytes a line: node, 1 if a bulletin or a message is waiting, tty (8), user (10), u32 login time |

A workstation's kernel makes these requests for its programs through
`/dev/iconnet` and INT 10h AX=4007h (any user may send MSG requests there;
only root the others). netbootd keeps everything in files that
the fileserver's own programs use too: `/var/apb` and `/var/who/<node>.<tty>`
(see `apps/net/iconnet.h`). It forgets a node's users when the node starts
(INFO), and all of them when netbootd starts.

FS is the network file system behind `/share` and `mount -t net` (the ELKS
side is `fs/iconfs`; the structures are in `include/linuxmt/iconfs.h`).
Offset 5 is the sub-request; offsets 6 to 11 and the data are `struct
nfs_args`: u16 inode, u16 second inode, u32 position, u16 count, u16 mode,
then a name or the data to write. The reply's status is 0 or an ELKS errno
(02 ENOENT, 13 EACCES, 17 EEXIST...); many replies carry the file's `struct
nfs_attr` at offset 12 (u16 inode, mode, links, uid, gid, u32 size, u32 time).
Inode numbers are netbootd's own: it remembers the paths of the 48 it used last
and finds a forgotten one again by searching the mounted folder.

| Sub | Request | Reply |
|---|---|---|
| 0 MOUNT | data: the fileserver folder's path | the folder's attributes |
| 1 GETATTR | inode | attributes |
| 2 LOOKUP | folder's inode, name | the file's attributes |
| 3 READ | inode, position, count | u16 at 6: bytes read (at most 256); the data at 12 |
| 4 WRITE | inode, position (mode 1: at the end), data (at most 244 bytes) | attributes |
| 5 READDIR | folder's inode, position | entries from offset 12: u16 inode, u32 next position, u8 name length, name |
| 6 CREATE, 7 MKDIR | folder's inode, mode, name | the new file's attributes |
| 8 UNLINK, 9 RMDIR | folder's inode, name | |
| 10 LINK | file's inode, folder's inode (second), name | attributes (`mv` is LINK, then UNLINK) |
| 11 TRUNC | inode, size: 0, or the size it has | |
| 12 SETATTR | inode, mode, time (position) | |

CREATE to LINK change something that a repeat would trip over, so netbootd
remembers the answer to each workstation's last one: the same request again
(same sequence number) gets the same answer.
