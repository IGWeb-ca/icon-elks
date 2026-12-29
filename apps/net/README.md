# Working together on a network: apb, who and /share

Messages between users (`apb`, `who`) and files shared by every machine
(`/share`), for an ELKS network of ICON workstations and a LEXICON fileserver.

The ICON's QNX had no `talk` between users: its `talk` was a terminal program
for a modem. What it had was the **all-points bulletin**, `apb`, and `who net`
to see who is logged in where. ELKS on the ICON has both, and they look as
QNX's did.

## apb

```
# apb Remember to save your stories
```

Everyone logged in, on every workstation and on the fileserver, sees it the
next time they press Enter at the shell (so it never breaks into what they are
doing, such as editing in vi):

```
** APB (14:05): Remember to save your stories **
```

- Anyone can send one. The time is the fileserver's.
- At most 63 characters, as on QNX (`APB: Message is too long.`).
- The last eight bulletins wait for everyone who hasn't seen them yet, and they
  all appear at the next Enter, oldest first. (On QNX, and on our disks made
  before 29 December 2026, a new one replaced the one before.)
- Someone who logs in later doesn't get bulletins sent before they logged in.

### To one node or one user

QNX's `apb` only went to everyone; ours can also go to one workstation or one
person (`who net` shows who is where):

```
# apb -n 17 Your printout is ready
# apb -u rob Lunch?
# apb -n 17 -u rob Lunch?
```

`-n 17` reaches everyone logged in on node 17, `-u rob` reaches every console
that rob is logged in on, and both together reach rob on node 17 only.
It shows the sender:

```
** APB from root on node 16 (14:07): Lunch? **
```

- If nobody it is for is logged in, `apb` says so (`apb: rob is not logged
  in`) and nothing is kept for later.
- Each person keeps the last three such messages they haven't seen; they all
  appear at their next Enter.

## who

```
# who net
Node  User      TTY     Sign-On-Time    Flags
   1  root      tty1    Dec-11  8:42 pm   -
  16  root      tty1    Dec-11  8:44 pm   A
  17  root      tty1    Dec-11  8:44 pm   -
```

| Command | Shows |
|---|---|
| `who` | the users of this machine |
| `who net` | the users of the whole network |
| `who 16` | the users of node 16 |
| `who am i` | you |

An **A** under Flags means a bulletin or a message is waiting for that user:
they haven't pressed Enter since it was sent. Only login shells are listed
(one for each console, Alt+F1 to F4, that someone has logged in on).

## Try it in icon-emu

1. Load the fileserver disk in the LEXICON and switch it on. Log in as `root`.
2. Switch on two workstations (ICON or ICON2) and log in as `root` on each.
3. On one workstation type `apb Hello everyone`, and `apb -n 17 Hello 17` for
   node 17 alone.
4. Press Enter on the other workstation and on the fileserver: the bulletin
   appears above the prompt.
5. Type `who net` anywhere.

A standalone machine (solo ICON or standalone ICON2) has `apb` and `who` too;
there they only reach its own consoles.

## How it works

- On a workstation, `apb`, `who` and the shell talk to the fileserver's
  `netbootd` through `/dev/iconnet`: the kernel passes each request to the
  network ICON BIOS (INT 10h AX=4007h), which sends it over ICONNET like a disk
  request. It is the MSG request in `os/netboot/PROTOCOL.md`.
- On the fileserver (or a standalone machine) they use the files directly:
  `/var/apb` holds the last eight bulletins, numbered, and `/var/who/<node>.<tty>` one entry
  for each login shell, with the messages waiting for it (node 0 is the
  machine itself).
- The shell (`ash`, see `iconapb.c` in the ELKS patch) registers a login shell
  when it starts, asks for new bulletins before each prompt and signs off
  when it ends. When a workstation is switched off without logging out,
  netbootd forgets its users the next time it starts.

| File | What it is |
|---|---|
| `iconnet.h` | the shared definitions, used by all of the programs and by the shell |
| `apb.c` | `/bin/apb` |
| `who.c` | `/bin/who` |
| `test-apb.ps1` | headless test: a fileserver and two workstations (`-Icon2` adds an ICON2, `-RamKb 1024` the 1 MB card) send bulletins and list users |
| `test-apb-to.ps1` | headless test of `apb -n` and `apb -u` (root and user1 on two workstations) |
| `test-apb-queue.ps1` | headless test that nothing is lost when several stations send before a reader presses Enter (`-Shared`: over a shared network) |
| `test-share.ps1` | headless test of `/share` with two workstations |

`os/netboot/make-images.sh` builds both programs and puts them on every disk.

## Shared files: /share

`/share` is the same folder on every machine of the network. It is a folder on
the fileserver's disk; each workstation mounts it when it starts (its start-up
says `/share: shared files on the fileserver`). Whatever one machine puts there,
the others see at once:

```
# echo Meeting at noon > /share/note.txt        (on node 16)
# cat /share/note.txt                           (on node 17, or the fileserver)
Meeting at noon
```

Everything works there as in any folder: `ls`, `cp`, `mv`, `rm`, `mkdir`,
`rmdir`, `vi`, `>>` to add to a file, and running programs kept there. It is the
way to hand work from one workstation to another, as the ICON's QNX users kept
their files on the fileserver.

- Speed: about 5 KB a second writing and 12 KB a second reading (a 50 KB
  program: 10 s to copy there, 4 s to read back).
- Other folders of the fileserver can be mounted the same way, by `root` on a
  workstation: `mkdir /lexicon; mount -t net / /lexicon` gives the whole
  fileserver disk. `umount /lexicon` takes it away again. At most 8 at a time.
- `mount` lists them as `fileserver(  net)`.
- Each file is read from and written to the fileserver at once; nothing is
  kept on the workstation. Two machines writing the same file at the same time
  mix their writes, as two programs on one machine would.
- Not possible there: symbolic links, special files, `mv` of a folder (ELKS
  renames by linking, which folders can't have), and shortening a file other than to nothing (ELKS has no
  `truncate`; a program that saves a whole file, such as vi, is fine).
- `/share` exists on the fileserver and on a standalone machine too, as an
  ordinary folder.

### How it works

ELKS on the workstations has a network file system, `fs/iconfs` in the ELKS
patch (`mount -t net DIR MOUNTPOINT`). Each read, write, look-up or directory
listing is a request to the fileserver's `netbootd` (the FS request in
`os/netboot/PROTOCOL.md`), which does it on its own disk and answers. A file is
named by its inode number on the fileserver; netbootd keeps the paths of the
files used last and finds the others under the mounted folders. A request that
changes something and is sent again because the answer was lost gets the same
answer again, so a file is never made or removed twice.

`test-share.ps1` (headless: a fileserver and two workstations use `/share`)
tests it.
