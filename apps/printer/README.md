# Printing from ELKS

The LEXICON fileserver has a parallel printer port. icon-emu puts a Panasonic
KX-P1091 (Epson FX-80 compatible) on it and turns what it prints into PDFs.
Under ELKS the port is `/dev/lp`, and ELKS's own `lp` command prints files on it.

```
lp notes.txt                  print a file
lp one.txt two.txt            print several, each starting on a new page
ls -l /bin | lp               print what a command shows
ps >/dev/lp                   send bytes straight to the printer, with no queue
```

`lp` returns at once. It puts each job in the queue (`/var/spool`) and `lpd`
prints the queue in the background, oldest first. Any user can print. A queued
file is read when its turn comes, so leave it in place until then.

- **In icon-emu:** the printout is finished when the printer has had nothing
  for 3 seconds. Jobs that follow each other without such a pause come out as
  one printout, each on its own page.
- **Printer off line:** the job waits, and after 5 seconds the console says so.
  It carries on when the printer is back on line. To give up instead, `kill`
  the `lpd` (its number is in `ps`) and delete `/var/spool/job*`.
- **After a restart:** jobs left in the queue print with the next `lp`.

## What lpd does to text

- Line ends become CR LF, tabs go to every 8th column, and the last page is fed out.
- Accented letters print. ELKS on the ICON uses code page 437, which the
  printer lacks, so `lpd` uses the printer's international character sets, or
  prints an accent and a letter in the same place. `«` and `»` print as `<` and
  `>`, and line-drawing characters as `+`, `-` and `|`. A character with no
  counterpart prints as `?`.
- From the first control code (such as ESC) on, a file is sent as it is, with
  none of the above, so files of Epson ESC/P codes and bit images print properly.

`/dev/lp` itself changes nothing: text sent straight to it needs its own CR LF.

## Which machines

| Machine | `lp` |
|---|---|
| Fileserver (LEXICON), solo ICON | prints on its own printer |
| ICON or ICON2 workstation on the network | prints on the fileserver's printer |
| Standalone ICON2 | icon-emu gives it no printer: `lpd: this machine has no printer` |

## Printing from a workstation

`lp` and `/dev/lp` work the same on a workstation, but the job goes over
ICONNET into the fileserver's queue, and the fileserver's console shows
`netbootd: node 16: print job, 432 bytes`. Differences:

- `lp` returns when the fileserver has the whole job, a few seconds for a page.
  The workstation keeps no queue of its own, because its disk has hardly any
  room, so it has no `/var/spool`.
- Several workstations can print at once. Each job is printed whole.
- Once `lp` has returned, the workstation can be switched off. A workstation
  switched off in the middle of sending prints nothing.
- While one program on the workstation is sending, another `lp` waits for it.

## How it works

The driver is `elks/arch/i86/drivers/char/lp-icon.c` in the ELKS tree (in
`os/elks-icon/icon.patch`, like the `lpd.c` changes):

| Signal | Where |
|---|---|
| Data | PPI B port B (FAC3), mode 1 output |
| STROBE | PPI A port C bit 2 (F987: 04h, then 05h) |
| BUSY | PPI B port C bit 6 (FAC5), high = busy or off line |

On a workstation the same driver hands what is written to the network ICON
BIOS (INT 10h AX=4006h), which sends it to `netbootd` on the fileserver, 256
bytes a packet (PRINT in `os/netboot/PROTOCOL.md`). When `/dev/lp` is closed,
`netbootd` puts the job in `/var/spool` in lpd's own format and starts `lpd`.
The job's file is called `raw...`, which tells lpd that the pages are already
laid out: the workstation's `lpd` did that. At boot the kernel says `lp: ICON
parallel port` or `lp: the fileserver's printer`.

`lpd` on the fileserver is setuid root (`/etc/rc.sys` sets that), so it can
print everybody's jobs whoever started it. It checks that the user may read the
file before queueing it.

It polls BUSY and sleeps while the printer is busy, so other programs keep
running. It doesn't use the printer's interrupt. FAC3 is also the clock chip's
register address, so a byte is written and strobed with interrupts off.

## Test

`test-printer.ps1 -Disk IMG` boots a fileserver disk headless, runs commands
that print, and saves each printout as a PDF in `out`:

```powershell
.\test-printer.ps1 -Disk ..\..\disks\release\LEXICON-ELKS-fileserver.img
.\test-printer.ps1 -Disk ... -Type 'lp /etc/passwd' -Style clean
.\test-printer.ps1 -Disk ... -Type 'lp /etc/passwd','ps' -OffLine
.\test-printer.ps1 -Disk ... -RamKb 1024      # the 1 MB card: ICON2 networks, and others set to 1 MB
```
