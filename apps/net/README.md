# Messages between workstations: apb and who

The ICON's QNX had no `talk` between users: its `talk` was a terminal program
for a modem. What it had was the **all-points bulletin**, `apb`, and `who net`
to see who is logged in where. ELKS on the ICON has both, and they behave as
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
- A new bulletin replaces one that a user has not seen yet.
- Someone who logs in later doesn't get bulletins sent before they logged in.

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

An **A** under Flags means a bulletin is waiting for that user: they haven't
pressed Enter since it was sent. Only login shells are listed (one for each
console, Alt+F1 to F4, that someone has logged in on).

## Try it in icon-emu

1. Load the fileserver disk in the LEXICON and switch it on. Log in as `root`.
2. Switch on two workstations (ICON or ICON2) and log in as `root` on each.
3. On one workstation type `apb Hello everyone`.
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
  `/var/apb` holds the latest bulletin and `/var/who/<node>.<tty>` one entry
  for each login shell (node 0 is the machine itself).
- The shell (`ash`, see `iconapb.c` in the ELKS patch) registers a login shell
  when it starts, asks for a new bulletin before each prompt and signs off
  when it ends. When a workstation is switched off without logging out,
  netbootd forgets its users the next time it starts.

| File | What it is |
|---|---|
| `iconnet.h` | the shared definitions, used by all of the programs and by the shell |
| `apb.c` | `/bin/apb` |
| `who.c` | `/bin/who` |
| `test-apb.ps1` | headless test: a fileserver and two workstations (`-Icon2` adds an ICON2, `-RamKb 1024` the 1 MB card) send bulletins and list users |

`os/netboot/make-images.sh` builds both programs and puts them on every disk.
