; iconbios.asm - a small PC-style BIOS for the Unisys/CEMCORP ICON (80186).
;
; The ICON's own ROM has no PC BIOS. This program gives an operating system
; written for PC-style BIOS calls (ELKS, as on the Philips :YES) the services
; it needs, implemented on the ICON's hardware:
;
;   INT 10h  text console on the 640x240 bitmap (80x25 cells of 8x9, ROM font)
;   INT 11h  equipment            INT 12h  memory size (448 KB)
;   INT 13h  drive A: the LEXICON's diskette drive, or a 720 KB diskette image
;            kept on the hard disk; drive C: an image on the hard disk
;   INT 16h  ICON keyboard        INT 19h  boot from drive A:
;   INT 1Ah  tick count           INT 08h  80186 timer 0 at 100 Hz
;
; It is loaded by the Rel 2.11 ROM's hard-disk loader (drive record +02/+04)
; to 7000:0000 (5000:0000 with the 1 MB card, and then moves itself to
; 7000:0000) and stays there. Memory map (512 KB machine, NVRAM memory
; option 2):
;   00000-6FFFF  free for the OS (INT 12h reports 448 KB)
;   70000-71FFF  this BIOS's code
;   72BA0-7769F  frame buffer page 2, free for graphics programs (INT 10h AH=40h)
;   77700-7AAFF  this BIOS's text shadow, sector buffer and stack
;   7ABA0-7F69F  frame buffer page 1 (the text console)
;
; The frame buffer's place follows NVRAM word 0's memory option, which the
; BIOS reads at start (mem_init). With the CEMCORP 1 MB card (an ICON2
; network's fileserver and ICONs) it is option 1: page 1 at 5ABA0, page 2 at
; 52BA0, so INT 12h reports 330 KB; the COM9026 RAM then sits where the
; 80186's mid-range chip selects put it (MCS3) instead of D8000.
;
; The network build (-DNET) also runs on an ICON2 workstation (icon-emu's
; ICON2, booted by its own ROM with the same netboot protocol). There it moves
; the 80186 control block back to FF00, uses the same memory map (the frame
; buffer's 16-word palette header in the 32 bytes below each page), and
; drives the ICON2's own display (F700/F708), keyboard (F7F0/F7F2) and
; COM9026 (F7EE/F7EF, RAM at F7800, a byte per address).
;
; A standalone ICON2 (the Disk card, booting its own AT disk with icon-emu's
; ICON2 ROM, which loads this BIOS the same way) is served by the disk build:
; the hard disk is then the AT task file at 1F0 (word data, sectors from 1)
; and the time comes from the Disk card's serial clock.
;
; Disk layout (physical 0-based blocks on the WD1002 drive, 4 heads x 17 spt):
;   0         ICON drive record (loader = blocks 2..17 1-based)
;   1-16      this BIOS (8 KB max)
;   17-1456   drive A: image, 1440 sectors (80 cyl x 2 heads x 9 spt)
;
; Build: nasm -f bin -o iconbios.bin iconbios.asm

        cpu 186
        org 0

BIOSSEG   equ 7000h
MEMKB_MAX equ 448               ; the OS ends where this BIOS starts
ROWS      equ 25
COLS      equ 80
CELLH     equ 9                 ; scan lines per text row
TOPLINE   equ 7                 ; (240 - 25*9) / 2
FONTSEG   equ 0F800h
FONTOFF   equ 3019h             ; Rel 2.11 ROM font, 10 bytes/char from 20h
TICK_COUNT equ 17898            ; 1.7898 MHz / 100

FD_BASE   equ 17                ; first physical block of drive A:
FD_SPT    equ 9
FD_HEADS  equ 2
FD_CYLS   equ 80
FD_TOTAL  equ FD_SPT*FD_HEADS*FD_CYLS
HD_SPT    equ 17
HD_SPC    equ 4*17

WD_DATA  equ 0FAA0h
WD_ERR   equ 0FAA2h
WD_COUNT equ 0FAA4h
WD_SEC   equ 0FAA6h
WD_CYLLO equ 0FAA8h
WD_CYLHI equ 0FAAAh
WD_SDH   equ 0FAACh
WD_CMD   equ 0FAAEh
AT_DATA  equ 1F0h             ; the ICON2 Disk card's AT disk (1F0-1F7)

        call entry              ; the ROM wants E8 here and POP AX at the target
        db 'ICONBIOS'
        ; for a network boot server: entry offset, and the ES:BX offset the
        ; ROM's network loader gets (it stores the server's node at +48h)
%ifdef NET
        dw net_reloc, srv_node-48h
%else
        dw 0, 0
%endif

%ifdef NET
; The ROM's network loader keeps its own variables at 7000:0000, so the
; image is loaded at 0060:0000 (as QNX's was) and moves itself up here.
net_reloc:
        cli
        cld
        mov bx, ax              ; an ICON2's ROM passes AL = boot server
        mov dx, 0F6FEh          ; 80186 control block at F600: an ICON2
        in ax, dx
        cmp al, 0F6h
        jne .copy
        mov [cs:srv_node], bl   ; (the ICON ROM stores it at ES:BX+48h)
.copy:  mov ax, cs
        mov ds, ax
        xor si, si
        mov ax, BIOSSEG
        mov es, ax
        xor di, di
        mov cx, 1000h
        rep movsw
        jmp BIOSSEG:start
%endif

entry:
        pop ax
start:  cli
        cld
%ifndef NET
        ; With the 1 MB card the ROM loads this at 5000:0000, below the screen
        ; at 5ABA0, where it would sit in memory the OS is given. Move up to
        ; BIOSSEG, where the 512 KB board and the ICON2 load it to begin with.
        mov ax, cs
        cmp ax, BIOSSEG
        je .here
        mov ds, ax
        xor si, si
        mov ax, BIOSSEG
        mov es, ax
        xor di, di
        mov cx, 1000h
        rep movsw
        jmp BIOSSEG:start
.here:
%endif
        mov ax, cs
        mov ds, ax
        mov ss, ax
        mov sp, stack_top

        ; ---- hardware ----
        mov dx, 0F6FEh          ; an ICON2: its ROM moved the 80186 control
        in ax, dx               ; block to F600; put it back where the ICON
        cmp al, 0F6h            ; and ELKS have it
        jne .icon1
        mov ax, 20FFh
        out dx, ax
        mov byte [icon2], 1
        mov byte [hd_first], 1  ; the Disk card's AT disk numbers sectors from 1
.icon1: mov dx, 0FF28h          ; mask every 80186 interrupt (we poll the keyboard)
        mov ax, 00FDh
        out dx, ax
        call mem_init           ; where the frame buffer and network RAM are
        call vid_hw             ; 640x240x1, page 1
        call pal_text           ; palette: pixel 0 dark blue, pixel 1 white

        ; ---- interrupt vectors ----
        xor ax, ax
        mov es, ax
        mov di, 0               ; every type -> dummy IRET first (e.g. the
        mov cx, 100h            ; :YES bell's INT 5Dh)
.vz:    mov word [es:di], int_dummy
        mov [es:di+2], cs
        add di, 4
        loop .vz
        mov si, vectab
.vt:    lodsw
        cmp ax, 0FFFFh
        je .vd
        mov di, ax
        shl di, 2
        lodsw
        mov [es:di], ax
        mov [es:di+2], cs
        jmp .vt
.vd:    mov word [es:1Eh*4], ddpt
        mov [es:1Eh*4+2], cs

        ; ---- BIOS data area ----
        mov ax, 40h
        mov es, ax
        xor di, di
        xor ax, ax
        mov cx, 128
        rep stosw
        mov word [es:10h], 0021h        ; equipment: 1 floppy, 80x25 colour
        mov ax, [memkb]
        mov word [es:13h], ax
        mov byte [es:49h], 3            ; video mode
        mov word [es:4Ah], COLS
        mov byte [es:84h], ROWS-1

%ifndef NET
        call layout_init
        cmp word [drv_c+D_TOTAL], 0
        je .nohd
        mov byte [es:75h], 1            ; one fixed disk
.nohd:  cmp word [drv_a+D_TOTAL], 0     ; no diskette image on the hard disk:
        jne .nofd                       ; A: is the LEXICON's diskette drive
        cmp byte [icon2], 0
        jne .nofd
        mov byte [fd_real], 1
        mov word [drv_a+D_TOTAL], FD_TOTAL      ; as a 720 KB one, until the OS
        mov word [drv_a+D_CYLS], FD_CYLS        ; has looked at the diskette
        mov word [drv_a+D_HEADS], FD_HEADS | FD_SPT<<8
.nofd:
%endif
        call vid_cls
        mov si, banner
        call puts

        ; ---- timer 0, 100 Hz, interrupt type 8 ----
        mov dx, 0FF56h
        xor ax, ax
        out dx, ax
        mov dx, 0FF50h
        out dx, ax
        mov dx, 0FF52h
        mov ax, TICK_COUNT
        out dx, ax
        mov dx, 0FF56h
        mov ax, 0E001h
        out dx, ax
        mov dx, 0FF32h          ; TCUCON: unmasked, priority 0
        xor ax, ax
        out dx, ax
        mov dx, 0FF28h
        mov ax, 00FEh           ; IMASK: only the timer
        out dx, ax
        sti
%ifdef NET
        call net_init           ; drives and time from the fileserver
        jnc .netok
        mov si, msg_nonet
        call puts
        int 18h
.netok: call cd_init            ; an ICON2's CD-ROM drive, as drive 81h
        cmp word [drv_c+D_TOTAL], 0
        je .nohd
        mov ax, 40h
        mov es, ax
        mov al, 1
        add al, [cd_here]
        mov byte [es:75h], al
.nohd:
%endif
        int 19h

vectab: dw 08h, int08
        dw 10h, int10
        dw 11h, int11
        dw 12h, int12
        dw 13h, int13
        dw 15h, int15
        dw 16h, int16
        dw 18h, int18
        dw 19h, int19
        dw 1Ah, int1a
        dw 0FFFFh

; diskette parameter table (INT 1Eh), 720 KB
ddpt:   db 0DFh, 02h, 25h, 02h, FD_SPT, 2Ah, 0FFh, 50h, 0F6h, 0Fh, 08h

int_dummy:
        iret

; ======================================================================
; INT 08h - timer tick
int08:
        push ax
        push dx
        push ds
        push cs
        pop ds
        add word [ticks], 1
        adc word [ticks+2], 0
        push es
        mov ax, 40h
        mov es, ax
        add word [es:6Ch], 1
        adc word [es:6Eh], 0
        pop es
        call kb_poll
        mov dx, 0FF22h          ; specific EOI, type 8
        mov ax, 8
        out dx, ax
        pop ds
        pop dx
        pop ax
        iret

; return from a BIOS call with CF as it is now (keeps the caller's other flags)
iret_cf:
        push bp
        mov bp, sp
        jc .set
        and word [bp+6], 0FFFEh
        pop bp
        iret
.set:   or word [bp+6], 1
        pop bp
        iret

; ======================================================================
; INT 11h / 12h / 15h / 18h / 1Ah
int11:  push ds
        push cs
        pop ds
        mov ax, 0020h           ; 80x25 colour
        cmp word [drv_a+D_TOTAL], 0
        je .nofd
        or al, 01h              ; one diskette drive
.nofd:  pop ds
        iret
int12:  mov ax, [cs:memkb]
        iret
int15:  mov ah, 86h
        stc
        jmp iret_cf
int18:  push cs
        pop ds
        mov si, msg_noboot
        call puts
.h:     hlt
        jmp .h

; INT 1Ah: 00 ticks; 02 time and 04 date from the fileserver's MSM5832 clock
int1a:  push ds
        push cs
        pop ds
        cmp ah, 00h
        je .ticks
        cmp ah, 02h
        je .time
        cmp ah, 04h
        je .date
        pop ds
        stc
        jmp iret_cf
.ticks: cli
        mov dx, [ticks]
        mov cx, [ticks+2]
        sti
        xor al, al
        jmp .ok
%ifdef NET
.time:  call net_time
        jmp .ok
.date:  mov cx, [net_date]
        mov dx, [net_date+2]
        jmp .ok
%else
.time:  cmp byte [icon2], 0
        jne .time2
        mov al, 5               ; H10: tens of hours in bits 0-1
        call rtc_get
        and al, 3
        mov ch, al
        mov al, 4
        call rtc_get
        shl ch, 4
        or ch, al
        mov al, 3
        call rtc_get
        and al, 7
        mov cl, al
        mov al, 2
        call rtc_get
        shl cl, 4
        or cl, al
        mov al, 1
        call rtc_get
        and al, 7
        mov dh, al
        xor al, al
        call rtc_get
        shl dh, 4
        or dh, al
        xor dl, dl
        jmp .ok
.date:  cmp byte [icon2], 0
        jne .date2
        mov al, 12
        call rtc_get
        mov cl, al
        mov al, 11
        call rtc_get
        shl cl, 4
        or cl, al               ; CL = year (BCD, 2 digits)
        mov ch, 19h
        cmp cl, 80h
        jae .c19
        mov ch, 20h
.c19:   mov al, 10
        call rtc_get
        and al, 1
        mov dh, al
        mov al, 9
        call rtc_get
        shl dh, 4
        or dh, al
        mov al, 8
        call rtc_get
        and al, 3
        mov dl, al
        mov al, 7
        call rtc_get
        shl dl, 4
        or dl, al
        jmp .ok
        ; a standalone ICON2: the Disk card's serial clock, registers in BCD
.time2: mov al, 22h             ; hours (24-hour mode)
        call srtc_get
        and al, 3Fh
        mov ch, al
        mov al, 21h             ; minutes
        call srtc_get
        mov cl, al
        mov al, 20h             ; seconds
        call srtc_get
        mov dh, al
        xor dl, dl
        jmp .ok
.date2: mov al, 26h             ; year, two digits
        call srtc_get
        mov cl, al
        mov ch, 19h
        cmp cl, 80h
        jae .d19
        mov ch, 20h
.d19:   mov al, 25h             ; month
        call srtc_get
        mov dh, al
        mov al, 24h             ; date
        call srtc_get
        mov dl, al
%endif
.ok:    pop ds
        clc
        jmp iret_cf

%ifndef NET
; srtc_get: AL = register (20h-26h) of the ICON2 Disk card's serial clock ->
; AL = its value (BCD). F040 bit 2 = chip select (low), bit 1 = data to the
; clock, bit 0 = shift clock; data back on F042 bit 6. The command byte goes
; out MSB first, taken on rising edges; the reply comes a bit after each
; falling edge (docs/icon2_hardware.md 14).
srtc_get:
        push bx
        push cx
        push dx
        mov bl, al
        mov dx, 0F040h
        mov al, 3               ; select, clock high
        out dx, al
        mov cx, 8
.o:     xor al, al
        shl bl, 1
        rcl al, 1
        shl al, 1               ; the bit -> data line (bit 1)
        or al, 1
        out dx, al
        and al, 2
        out dx, al              ; clock low
        or al, 1
        out dx, al              ; rising edge: the clock takes the bit
        loop .o
        mov cx, 8
.i:     xor al, al
        out dx, al              ; falling edge: the next bit comes out
        mov dx, 0F042h
        in al, dx
        shl al, 1
        shl al, 1               ; bit 6 -> CF
        rcl bl, 1
        mov dx, 0F040h
        mov al, 1
        out dx, al
        loop .i
        mov al, 7               ; deselect
        out dx, al
        mov al, bl
        pop dx
        pop cx
        pop bx
        ret
%endif

; rtc_get: AL = MSM5832 register -> AL = its 4 bits (docs/nvram_rtc_disk_install.md ??2)
rtc_get:
        push dx
        push bx
        mov bl, al
        mov dx, 0FA86h          ; HOLD
        mov al, 1
        out dx, al
        mov dx, 0FA80h          ; not writing
        xor al, al
        out dx, al
        mov dx, 0FAC3h          ; register address
        mov al, bl
        out dx, al
        mov dx, 0FA82h          ; READ
        xor al, al
        out dx, al
        mov dx, 0FA80h
        in al, dx
        and al, 0Fh
        mov bl, al
        mov dx, 0FA82h
        mov al, 1
        out dx, al
        mov dx, 0FA86h
        xor al, al
        out dx, al
        mov al, bl
        pop bx
        pop dx
        ret

; ======================================================================
; INT 19h - boot the drive the disk layout names (A: = 00h or C: = 80h)
int19:
        sti
        push cs
        pop ds
        mov cx, 3
.try:   push cx
        xor ax, ax
        mov es, ax
        mov bx, 7C00h
        mov ax, 0201h
        mov cx, 0001h
        mov dl, [boot_drive]
        xor dh, dh
        int 13h
        pop cx
        jnc .go
        loop .try
        jmp int18
.go:    mov dl, [cs:boot_drive]
        xor ax, ax
        mov ds, ax
        mov es, ax
        xor dh, dh
        jmp 0:7C00h

; ======================================================================
; INT 13h - drive A: (00h) and drive C: (80h), both regions of the WD1002 disk
int13:
        sti
        cld
        push ds
        push si
        push di
        push bp
        push cs
        pop ds
        cmp ah, 00h
        je .ok0
        cmp ah, 01h
        je .status
        call drive_sel          ; SI -> drive table entry; CF = no such drive
        jc .nodrv
        cmp ah, 02h
        je .rw
        cmp ah, 03h
        je .rw
        cmp ah, 08h
        je .params
        cmp ah, 15h
        je .type
        cmp ah, 04h
        je .ok0
        cmp ah, 05h
        je .ok0
        cmp ah, 0Ch             ; seek
        je .ok0
        cmp ah, 10h             ; drive ready
        je .ok0
        cmp ah, 11h             ; recalibrate
        je .ok0
        cmp ah, 16h
        je .ok0
%ifdef NET
        cmp ah, 60h             ; take the LEXICON's diskette drive
        je .share
        cmp ah, 61h             ; give it back
        je .share
%endif
.bad:   mov ah, 01h
        jmp .err
.nodrv: mov ah, 01h
        jmp .err
%ifdef NET
; Only one machine at a time can use the LEXICON's diskette drive. ELKS takes
; it when it opens /dev/fd0 and gives it back when it closes it. Returns CF
; and AH = B3h if another machine has it, 80h if there is no diskette.
.share: or dl, dl
        jnz .bad
        cmp byte [fd_real], 0
        je .bad
        call net_fd
        jc .err
        jmp .ok0
%endif
.status:
        mov ah, [disk_status]
        clc
        jmp .out
.ok0:   xor ah, ah
        mov [disk_status], ah
        clc
        jmp .out
.type:  test dl, 80h
        jnz .typehd
        mov ah, 01h             ; diskette, no change line
        clc
        jmp .out
.typehd:
        mov cx, [si+D_TOTAL+2]
        mov dx, [si+D_TOTAL]
        mov ah, 03h             ; fixed disk
        clc
        jmp .out
.params:
        xor ax, ax
        mov cx, [si+D_CYLS]
        dec cx                  ; last cylinder
        xchg ch, cl             ; CH = low 8 bits
        ror cl, 1
        ror cl, 1
        and cl, 0C0h            ; bits 8-9 into CL 7-6
        or cl, [si+D_SPT]
        mov dh, [si+D_HEADS]
        dec dh
        mov dl, 1               ; one drive of this kind
        test byte [si+D_ID], 80h
        jnz .phdhd
        mov bl, 03h             ; 720 KB diskette
        push cs
        pop es
        mov bp, sp
        mov word [ss:bp+2], ddpt        ; the DI that .out pops
        jmp .phd
.phdhd:
%ifdef NET
        add dl, [cd_here]       ; C: and the CD-ROM drive
%endif
.phd:   mov [disk_status], ah
        clc
        jmp .out
.rw:    ; AL = count, CH = cyl low, CL = sector | cyl high << 6, DH = head, ES:BX
        push bx                 ; popped at .rwdone / .rwerr
        push cx
        push dx
        mov [rw_cmd], ah
        mov [rw_count], al
        mov byte [rw_done], 0
%ifndef NET
        or dl, dl
        jnz .lba
        cmp byte [fd_real], 0
        jne .fd
%else
        cmp dl, 81h                     ; the CD-ROM can't be written
        jne .notcd
        cmp byte [rw_cmd], 03h
        jne .lba
.prot:  mov ah, 03h                     ; write protected
        jmp .rwerr
.notcd: or dl, dl
        jnz .lba
        cmp byte [fd_real], 0
        je .lba
        cmp byte [rw_cmd], 03h
        jne .fdchk
        cmp byte [drv_a+D_BASE], 0      ; from net_fd: 1 if it is write-protected
        jne .prot
.fdchk:
        mov al, cl                      ; the OS finds out the diskette's format
        and al, 3Fh                     ; by trying: no such sector is an error
        cmp al, [si+D_SPT]
        ja .notfound
        cmp dh, [si+D_HEADS]
        jae .notfound
%endif
.lba:
        ; lba = (cyl*heads + head)*spt + sector-1, 32 bits
        mov al, cl
        xor ah, ah
        shl ax, 1
        shl ax, 1
        mov al, ch              ; AX = cylinder (10 bits)
        mov bl, [si+D_HEADS]
        xor bh, bh
        push dx
        mul bx                  ; fits in 16 bits for any BIOS geometry
        pop dx
        mov bl, dh
        add ax, bx
        mov bl, [si+D_SPT]
        mul bx                  ; DX:AX
        mov bl, cl
        and bl, 3Fh
        dec bl
        add ax, bx
        adc dx, 0
        mov [rw_lba], ax
        mov [rw_lba+2], dx
        call rw_buf
.sect:  mov al, [rw_done]
        cmp al, [rw_count]
        jae .rwdone
        mov ax, [rw_lba]
        mov dx, [rw_lba+2]
        cmp dx, [si+D_TOTAL+2]
        jb .inr
        ja .notfound
        cmp ax, [si+D_TOTAL]
        jae .notfound
.inr:
%ifdef NET
        cmp byte [si+D_ID], 81h
        jne .nets
        call cd_sector
        jmp .next
.nets:  call net_sector
%else
        add ax, [si+D_BASE]
        adc dx, [si+D_BASE+2]
        call wd_setup
        cmp byte [rw_cmd], 03h
        je .write
        call wd_read
        jmp .next
.write: call wd_write
%endif
.next:  jc .ioerr
        add word [rw_lba], 1
        adc word [rw_lba+2], 0
        add word [rw_seg], 20h
        inc byte [rw_done]
        jmp .sect
%ifndef NET
; The diskette drive is drive 3 of the WD1002, with sectors numbered from 1.
; The caller's cylinder, head and sector go to it as they are, so any format
; the controller can read will do; nothing here goes past the end of a track.
.fd:    mov byte [wd_tries], 12         ; about 3 s: the motor may have to start
        mov [rw_lba], cx                ; CH = cylinder, CL = sector
        and dh, 1
        or dh, 0B8h                     ; 512-byte sectors, drive 3, head
        mov [rw_lba+2], dh
        call rw_buf
.fdsec: mov al, [rw_done]
        cmp al, [rw_count]
        jae .fdok
        mov cx, [rw_lba]
        add al, cl
        mov bl, 3
        call hd_out                     ; sector
        mov al, [rw_lba+2]
        mov bl, 6
        call hd_out                     ; drive and head
        mov al, ch
        mov bl, 4
        call hd_out                     ; cylinder
        xor al, al
        mov bl, 5
        call hd_out
        mov al, 1
        mov bl, 2
        call hd_out                     ; one sector
        cmp byte [rw_cmd], 03h
        je .fdwr
        call wd_read
        jmp .fdnext
.fdwr:  call wd_write
.fdnext:
        jc .fderr
        add word [rw_seg], 20h
        inc byte [rw_done]
        jmp .fdsec
.fdok:  mov byte [wd_tries], 1
        jmp .rwdone
.fderr: mov byte [wd_tries], 1
        mov bl, 1
        call hd_port
        in al, dx
        mov ah, 04h                     ; sector not found
        test al, 10h
        jnz .rwerr
        mov ah, 80h                     ; no diskette in the drive, or (writing)
        cmp byte [rw_cmd], 03h          ; a write-protected one
        jne .rwerr
        mov ah, 03h
        jmp .rwerr
%endif
.rwdone:
        pop dx
        pop cx
        pop bx
        mov al, [rw_done]
        xor ah, ah
        mov [disk_status], ah
        clc
        jmp .out
.notfound:
        mov ah, 04h
        jmp .rwerr
.ioerr: mov ah, 10h
.rwerr: pop dx
        pop cx
        pop bx
        mov al, [rw_done]
.err:   mov [cs:disk_status], ah
        stc
.out:   pop bp
        pop di
        pop si
        pop ds
        jmp iret_cf

; rw_buf: the caller's ES:BX (its BX on the stack above its CX and DX) to
; rw_seg:rw_off, with the offset below 16, so each sector is 20h paragraphs
rw_buf:
        mov bp, sp
        mov ax, [ss:bp+6]       ; the caller's BX
        mov bx, ax
        shr ax, 4
        mov di, es
        add di, ax
        mov [rw_seg], di
        and bx, 0Fh
        mov [rw_off], bx
        ret

; drive_sel: DL = BIOS drive -> SI = its table entry, CF if absent. DS = CS.
drive_sel:
        mov si, drv_a
        cmp dl, 00h
        je .chk
        mov si, drv_c
        cmp dl, 80h
        je .chk
%ifdef NET
        mov si, drv_cd
        cmp dl, 81h
        je .chk
%endif
        stc
        ret
.chk:   cmp word [si+D_TOTAL], 0
        jne .yes
        cmp word [si+D_TOTAL+2], 0
        jne .yes
        stc
        ret
.yes:   clc
        ret

; drive table entries
D_ID    equ 0                   ; BIOS drive number
D_BASE  equ 1                   ; first physical block (u32)
D_TOTAL equ 5                   ; sectors (u32)
D_CYLS  equ 9                   ; u16
D_HEADS equ 11                  ; u8
D_SPT   equ 12                  ; u8

; read the layout from block 0 (+40h: 'ICBI', then the fields below)
; and the physical geometry (+13h heads, +1Ch sectors per track)
layout_init:
        push es
        push cs
        pop es
        mov word [rw_seg], cs
        mov word [rw_off], secbuf
        xor ax, ax
        xor dx, dx
        mov word [hd_spc], 4*17         ; enough to address block 0
        mov word [hd_spt], 17
        call wd_setup
        call wd_read
        jc .done
        mov al, [secbuf+13h]
        xor ah, ah
        mov bx, [secbuf+1Ch]
        or ax, ax
        jz .geo
        or bx, bx
        jz .geo
        mov [hd_spt], bx
        mul bx
        mov [hd_spc], ax
.geo:   cmp word [secbuf+40h], 'IC'
        jne .done
        cmp word [secbuf+42h], 'BI'
        jne .done
        mov si, secbuf+44h
        mov di, drv_a+1
        mov cx, 12
        rep movsb
        mov di, drv_c+1
        mov cx, 12
        rep movsb
        lodsb
        mov [boot_drive], al
.done:  pop es
        ret

; The hard disk: the LEXICON's WD1002 (task file at FAA0, every other port,
; byte data, sectors numbered from 0) or, on an ICON2, the Disk card's AT
; disk (task file at 1F0, word data, sectors numbered from 1).
; hd_port: BL = task-file register (0 = data ... 7 = command) -> DX = port
hd_port:
        push bx
        xor bh, bh
        cmp byte [icon2], 0
        jne .at
        shl bx, 1
        lea dx, [bx+WD_DATA]
        pop bx
        ret
.at:    lea dx, [bx+AT_DATA]
        pop bx
        ret

; hd_out: AL to task-file register BL
hd_out: push dx
        call hd_port
        out dx, al
        pop dx
        ret

; select 0-based physical block DX:AX (task file without the command)
wd_setup:
        push ax
        push bx
        push cx
        push dx
        div word [hd_spc]       ; AX = cylinder, DX = block in cylinder
        mov cx, ax
        mov ax, dx
        div byte [hd_spt]       ; AL = head, AH = sector (0-based)
        add ah, [hd_first]
        xchg al, ah
        mov bl, 3
        call hd_out             ; sector
        mov al, ah
        and al, 0Fh
        or al, 0A0h
        mov bl, 6
        call hd_out             ; drive 0, head
        mov al, cl
        mov bl, 4
        call hd_out             ; cylinder low
        mov al, ch
        mov bl, 5
        call hd_out             ; cylinder high
        mov al, 1
        mov bl, 2
        call hd_out             ; one sector
        pop dx
        pop cx
        pop bx
        pop ax
        ret

wd_wait:                        ; wait for not BSY; AL = status; CF on timeout
        push bx
        push cx
        mov bl, 7
        call hd_port
        mov bl, [wd_tries]
        mov cx, 0
.w:     in al, dx
        test al, 80h
        jz .ok
        loop .w
        dec bl
        jnz .w
        pop cx
        pop bx
        stc
        ret
.ok:    pop cx
        pop bx
        clc
        ret

wd_read:                        ; one sector to rw_seg:rw_off
        push bx
        mov al, 20h
        mov bl, 7
        call hd_out
        call wd_wait
        jc .e
        test al, 01h
        jnz .e
        test al, 08h
        jz .e
        push es
        mov es, [rw_seg]
        mov di, [rw_off]
        mov bl, 0
        call hd_port
        cmp byte [icon2], 0
        jne .w
        mov cx, 512
        rep insb
        jmp .d
.w:     mov cx, 256
        rep insw
.d:     pop es
        pop bx
        clc
        ret
.e:     pop bx
        stc
        ret

wd_write:                       ; one sector from rw_seg:rw_off
        push bx
        mov al, 30h
        mov bl, 7
        call hd_out
        call wd_wait
        jc .e
        test al, 08h
        jz .e
        mov bl, 0
        call hd_port
        mov bl, [icon2]
        push ds
        push si
        mov si, [rw_off]
        mov ds, [rw_seg]
        or bl, bl
        jnz .w
        mov cx, 512
        rep outsb
        jmp .d
.w:     mov cx, 256
        rep outsw
.d:     pop si
        pop ds
        call wd_wait
        jc .e
        test al, 21h            ; ERR or write fault
        jnz .e
        pop bx
        clc
        ret
.e:     pop bx
        stc
        ret

; ======================================================================
; INT 16h - keyboard
int16:
        sti
        push ds
        push bx
        push cs
        pop ds
        cmp ah, 00h
        je .get
        cmp ah, 10h
        je .get
        cmp ah, 01h
        je .peek
        cmp ah, 11h
        je .peek
        cmp ah, 02h
        je .shift
        cmp ah, 12h
        je .shift
        pop bx
        pop ds
        iret
.get:   cli
        call kb_poll
        mov bx, [kb_head]
        cmp bx, [kb_tail]
        jne .have
        sti
        hlt
        jmp .get
.have:  mov ax, [kbuf+bx]
        add bx, 2
        and bx, 255
        mov [kb_head], bx
        sti
        pop bx
        pop ds
        iret
.peek:  cli
        call kb_poll
        mov bx, [kb_head]
        cmp bx, [kb_tail]
        je .none
        mov ax, [kbuf+bx]
        sti
        pop bx
        pop ds
        ; ZF = 0: key ready
        push bp
        mov bp, sp
        and word [bp+6], 0FFBFh
        pop bp
        iret
.none:  sti
        pop bx
        pop ds
        push bp
        mov bp, sp
        or word [bp+6], 0040h
        pop bp
        iret
.shift: mov al, [kb_flags]
        pop bx
        pop ds
        iret

; kb_poll: drain the keyboard latch into the buffer. DS = CS. Keeps registers.
KF_SHIFT equ 01h
KF_CTRL  equ 02h
KF_CAPS  equ 04h
KF_ALT   equ 08h
KF_CURS  equ 10h
kb_poll:
        push ax
        push bx
        push dx
        cmp byte [icon2], 0
        jne .i2
.again: mov dx, 0F981h
        in al, dx
        test al, 80h
        jz .done
        mov dx, 0F920h
        in al, dx
        not al
        out dx, al              ; acknowledge
        call kb_key
        jmp .again
.done:  pop dx
        pop bx
        pop ax
        ret
.i2:    mov dx, 0F7F0h          ; ICON2: bit 4 = a byte waiting in F7F2
        in al, dx
        test al, 10h
        jz .done
        mov dx, 0F7F2h
        in al, dx
        call kb_i2
        jmp .i2

; kb_i2: AL = a byte from the ICON2 keyboard: a key number (PC-like), F0h
; before a release, F1h-F4h and two bytes of trackball movement. Keys go
; on as the ICON keys they match.
kb_i2:
        cmp byte [i2_skip], 0
        je .k
        dec byte [i2_skip]      ; a trackball count: both go to ball_x, ball_y
        xor ah, ah
        mov bl, [i2_pkt]        ; F1 = +a +b, F2 = +a -b, F3 = -a -b, F4 = -a +b
        cmp byte [i2_skip], 0
        je .tb
        cmp bl, 0F3h            ; a: across, + to the right
        jb .ta
        neg ax
.ta:    mov [i2_a], ax          ; (together, once b has come)
        ret
.tb:    cmp bl, 0F2h            ; b: + upwards; ball_y counts downwards
        je .tbn
        cmp bl, 0F3h
        je .tbn
        neg ax
.tbn:   add [ball_y], ax
        mov ax, [i2_a]
        add [ball_x], ax
        ret
.k:     cmp al, 0F0h
        jne .n
        mov byte [i2_brk], 80h
        ret
.n:     jb .key
        cmp al, 0F4h
        ja .ret0                ; FAh acknowledgements and the like
        mov [i2_pkt], al        ; trackball: two counts follow
        mov byte [i2_skip], 2
        ret
.key:   mov ah, [i2_brk]
        mov byte [i2_brk], 0
        cmp al, 39h             ; Caps Lock: a key on the ICON2, a lock
        jne .ar                 ; (pressed = on) on the ICON
        or ah, ah
        jnz .ret0
        mov al, 3Fh
        test byte [kb_flags], KF_CAPS
        jz .ic
        or al, 80h
        jmp .ic
.ar:    cmp al, 45h             ; arrows: PC scan codes
        jb .tab
        cmp al, 48h
        ja .ent
        or ah, ah
        jnz .ret0
        mov bl, al
        xor bh, bh
        mov ah, [i2arrow+bx-45h]
        xor al, al
        jmp kb_key.put
.ent:   cmp al, 66h             ; the keypad's ENTER
        jne .tab
        mov al, 29h
.tab:   cmp al, 60h
        jae .ret0
        mov bl, al
        xor bh, bh
        mov al, [i2keys+bx]
        or al, al
        jz .ret0
        or al, ah
.ic:    jmp kb_key
.ret0:  ret

i2arrow db 48h, 4Bh, 50h, 4Dh   ; up, left, down, right
; ICON2 key number -> ICON key number (0: none), pairing keys that type the
; same characters
i2keys:
        db 000h, 00Eh, 002h, 003h, 004h, 005h, 006h, 007h, 008h, 009h, 00Ah, 00Bh, 00Ch, 00Dh, 00Fh, 011h
        db 012h, 013h, 014h, 015h, 016h, 017h, 018h, 019h, 01Ah, 01Bh, 01Fh, 020h, 043h, 021h, 022h, 023h
        db 024h, 025h, 026h, 027h, 028h, 029h, 02Ah, 02Bh, 02Ch, 02Dh, 030h, 031h, 032h, 033h, 034h, 035h
        db 036h, 037h, 038h, 039h, 03Ah, 03Bh, 03Eh, 041h, 040h, 03Fh, 042h, 000h, 000h, 000h, 000h, 000h
        db 000h, 000h, 000h, 044h, 001h, 000h, 000h, 000h, 000h, 045h, 047h, 048h, 049h, 04Ah, 04Bh, 04Ch
        db 04Dh, 04Eh, 04Fh, 050h, 046h, 051h, 052h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h, 000h

; kb_key: AL = ICON key code (bit 7 = release)
kb_key:
        mov ah, al
        and al, 7Fh
        cmp al, 67h
        jae .ret                ; 7F repeat tick, FF idle
        ; modifiers
        mov bl, KF_SHIFT
        cmp al, 30h
        je .mod
        cmp al, 3Bh
        je .mod
        mov bl, KF_CTRL
        cmp al, 21h
        je .mod
        mov bl, KF_CAPS
        cmp al, 3Fh
        je .mod
        mov bl, KF_CURS
        cmp al, 2Fh
        je .mod
        mov bl, KF_ALT
        cmp al, 41h
        je .mod
        test ah, 80h
        jnz .ret                ; other releases
        mov bl, al
        xor bh, bh
        ; dead accent keys: the accent goes on the next letter typed
        cmp al, 1Eh
        je .dead
        cmp al, 2Eh
        je .dead
        ; cursor keys on the keypad while CURSOR LOCK is on
        test byte [kb_flags], KF_CURS
        jz .nocur
        mov dl, [padscan+bx-53h]
        cmp bl, 53h
        jb .nocur
        or dl, dl
        jz .nocur
        mov ah, dl
        xor al, al
        jmp .put
.nocur: test byte [kb_flags], KF_ALT
        jz .noalt
        cmp bl, 3Eh             ; Alt+Pause = Ctrl-Q (resume)
        jne .altf
        mov ax, 0011h
        jmp .put
.altf:  cmp bl, 47h             ; Alt+F1..F4 = PC scan codes 68h-6Bh
        jb .noalt
        cmp bl, 4Ah
        ja .noalt
        mov ah, bl
        add ah, 68h-47h
        xor al, al
        jmp .put
.noalt: mov ah, [scantab+bx]    ; PC scan code
        test byte [kb_flags], KF_SHIFT
        jz .unsh
        mov al, [shifttab+bx]
        jmp .gotc
.unsh:  mov al, [normtab+bx]
.gotc:  test byte [kb_flags], KF_CAPS
        jz .nocaps
        mov dl, 90h             ; CAPS also works on the accented keys
        cmp al, 82h
        je .cx
        mov dl, 82h
        cmp al, 90h
        je .cx
        mov dl, 80h
        cmp al, 87h
        je .cx
        mov dl, 87h
        cmp al, 80h
        jne .cl
.cx:    mov al, dl
        jmp .nocaps
.cl:    cmp al, 'a'
        jb .up2
        cmp al, 'z'
        ja .nocaps
        sub al, 20h
        jmp .nocaps
.up2:   cmp al, 'A'
        jb .nocaps
        cmp al, 'Z'
        ja .nocaps
        add al, 20h
.nocaps:
        test byte [kb_flags], KF_CTRL
        jz .noctl
        cmp al, 40h
        jb .noctl
        cmp al, 80h
        jae .noctl
        and al, 1Fh
.noctl: mov dl, [kb_dead]       ; an accent waiting from a dead key?
        or dl, dl
        jz .nodead
        mov byte [kb_dead], 0
        or al, al
        jz .nodead
        call compose
.nodead:
        or ax, ax
        jz .ret
.put:   mov bx, [kb_tail]
        mov dx, bx
        add dx, 2
        and dx, 255
        cmp dx, [kb_head]
        je .ret                 ; full
        mov [kbuf+bx], ax
        mov [kb_tail], dx
.ret:   ret
.mod:   test ah, 80h
        jnz .modoff
        or [kb_flags], bl
        ret
.modoff:
        not bl
        and [kb_flags], bl
        ret
.dead:  mov ah, 1               ; 1E: 1 circumflex, shifted 2 diaeresis
        cmp al, 1Eh
        je .d1
        mov ah, 3               ; 2E: 3 grave, shifted 4 acute
.d1:    test byte [kb_flags], KF_SHIFT
        jz .d2
        inc ah
.d2:    mov [kb_dead], ah
        ret

; compose: AL = character typed after a dead key, DL = accent (1-4).
; Returns AL = the accented CP437 letter, the accent itself after a space,
; or the plain character when there is no such letter.
compose:
        push cx
        push si
        cmp al, ' '
        jne .find
        mov bl, dl
        xor bh, bh
        mov al, [accchr+bx-1]
        jmp .done
.find:  mov si, comptab
.next:  mov cx, [si]            ; CL = accent, CH = letter
        or cl, cl
        jz .done
        cmp cl, dl
        jne .skip
        cmp ch, al
        jne .skip
        mov al, [si+2]
        jmp .done
.skip:  add si, 3
        jmp .next
.done:  pop si
        pop cx
        ret

; ======================================================================
; INT 10h - video
int10:
        sti
        cld
        push ds
        push es
        push si
        push di
        push bp
        push cs
        pop ds
        push ax
        call cur_hide
        pop ax
        cmp ah, 0Eh
        je .tty
        cmp ah, 02h
        je .setcur
        cmp ah, 03h
        je .getcur
        cmp ah, 09h
        je .wca
        cmp ah, 0Ah
        je .wc
        cmp ah, 06h
        je .scrup
        cmp ah, 07h
        je .scrdn
        cmp ah, 08h
        je .rdca
        cmp ah, 0Fh
        je .state
        cmp ah, 00h
        je .mode
        cmp ah, 40h
        je .icon
        jmp .out                ; 01 cursor shape, 05 page and the rest: ignored
.icon:  ; ICON graphics support. AL=1: AX = page 1 segment (the console),
        ; BX = page 2 segment, CX = 'IC', ES:DX = font for CP437 80h-AFh
        ; (9 bytes a glyph, top line first). AL=2: a program takes the screen:
        ; text output only updates the shadow, both pages are free.
        ; AL=0: back to the text console
        ; (640x240x1, page 1, console colours) and redraw it from the shadow.
        ; AL=3: machine facts: AX = COM9026 RAM segment (its byte n at
        ; 2n, or at n on an ICON2), BX = KB for the OS, CX = 'IC',
        ; DX = 0 ICON, 1 ICON2.
        ; AL=4: RAM beyond INT 12h's, range BX (0, 1): segments AX to DX
        ; (AX = 0: no such range), CX = 'IC'.
        ; AL=5 (ICON2): AX = trackball X, DX = Y (counts, + right and
        ; down), CX = 'IC', ES:BX = the text font for 20h-7Fh (9 bytes a
        ; glyph, top line first).
        ; AL=6: print on the fileserver's printer (the network BIOS only).
        ; BL = 2: can it? BL = 0: add CX bytes (1-256) from ES:DI to the
        ; print job, at offset DX:SI in it (0 starts a new job). BL = 1: the
        ; job is complete, DX:SI bytes. Returns CX = 'IC' (0: no network
        ; printing), AX = 0 ok, 0FFh no answer, else netbootd's status.
        ; It shares the disk requests' buffers, so only the kernel may call it.
        ; AL=7: a request to netbootd (the network BIOS only): ES:DI = the
        ; packet (os/netboot/PROTOCOL.md; the BIOS fills in 'IN', status
        ; and sequence), CX = its length (12-268). The reply replaces it
        ; (268 bytes). Returns CX = 'IC' and AX as AL=6 does. Kernel only.
        ; On an ICON2, AL=1 returns CX = 'I2': its display is not the
        ; ICON's, so ICON graphics programs must not take it.
        cmp al, 3
        je .iinfo
        cmp al, 4
        je .imem
        cmp al, 5
        je .iball
        cmp al, 6
        je .iprt
        cmp al, 7
        je .ireq
        cmp al, 2
        je .igfx
        cmp al, 1
        jne .itext
        mov ax, [vidseg]
        mov bx, ax
        sub bx, 800h
        mov cx, 'IC'
        cmp byte [icon2], 0
        je .ic1
        mov cx, 'I2'
.ic1:
        mov dx, xfont
        push ax
        call cur_show
        pop ax
        pop bp
        pop di
        pop si
        pop es                  ; drop the caller's ES: return ES = this BIOS
        push cs
        pop es
        pop ds
        iret
.igfx:  mov byte [gfx_on], 1      ; the cursor is already off (cur_hide above)
        jmp .out
.iball: pushf                   ; take the packets waiting (no INT 16h
        cli                     ; from a timer may come in between)
        call kb_poll
        popf
        mov ax, [ball_x]
        mov dx, [ball_y]
        mov cx, 'IC'
        mov bx, afont
        push ax
        call cur_show
        pop ax
        pop bp
        pop di
        pop si
        pop es                  ; drop the caller's ES: return ES = this BIOS
        push cs
        pop es
        pop ds
        iret
.iinfo: mov ax, [arcseg]
        mov bx, [memkb]
        mov cx, 'IC'
        mov dl, [icon2]
        xor dh, dh
        jmp .out
.imem:  xor ax, ax
        xor dx, dx
        mov cx, 'IC'
        cmp bx, 2
        jae .out
        shl bx, 2
        mov ax, [xmem+bx]
        mov dx, [xmem+bx+2]
        jmp .out
.ireq:
%ifdef NET
        call net_req
        jmp .inet
%endif
.iprt:
%ifdef NET
        call net_print
.inet:  mov cx, 'IC'
%else
        mov ax, 0FFh
        xor cx, cx
%endif
        jmp .out
.itext: call vid_text
        jmp .out
.tty:   call tty_out
        jmp .out
.setcur:
        cmp dh, ROWS
        jae .out
        cmp dl, COLS
        jae .out
        mov [row], dh
        mov [col], dl
        jmp .out
.getcur:
        mov dh, [row]
        mov dl, [col]
        mov cx, 0607h
        jmp .out
.wca:   ; AL = char, BL = attribute, CX = count
        mov ah, bl
        jmp .wloop
.wc:    mov ah, 07h
.wloop: jcxz .out
        push word [row]
.w1:    call put_cell
        inc byte [col]
        cmp byte [col], COLS
        jb .w2
        mov byte [col], 0
        inc byte [row]
        cmp byte [row], ROWS
        jae .w3
.w2:    loop .w1
.w3:    pop word [row]
        jmp .out
.rdca:  call shadow_ptr
        mov ax, [shadow+bx]
        jmp .out
.state: mov ah, COLS
        mov al, 3
        mov bh, 0
        jmp .out
.mode:  call vid_cls
        jmp .out
.scrup: ; AL lines (0 = clear), BH attr, CH/CL top-left, DH/DL bottom-right
        call scroll_up
        jmp .out
.scrdn: call scroll_down
.out:   push ax
        call cur_show
        pop ax
        pop bp
        pop di
        pop si
        pop es
        pop ds
        iret

; tty_out: AL = character, teletype semantics
tty_out:
        cmp al, 0Dh
        je .cr
        cmp al, 0Ah
        je .lf
        cmp al, 08h
        je .bs
        cmp al, 07h
        je .ret
        mov ah, 07h
        call put_cell
        inc byte [col]
        cmp byte [col], COLS
        jb .ret
        mov byte [col], 0
.lf:    inc byte [row]
        cmp byte [row], ROWS
        jb .ret
        mov byte [row], ROWS-1
        push ax
        push bx
        push cx
        push dx
        mov ax, 0601h
        mov bh, 07h
        xor cx, cx
        mov dx, ((ROWS-1) << 8) | (COLS-1)
        call scroll_up
        pop dx
        pop cx
        pop bx
        pop ax
.ret:   ret
.cr:    mov byte [col], 0
        ret
.bs:    cmp byte [col], 0
        je .ret
        dec byte [col]
        ret

puts:   ; DS:SI, zero-terminated, through INT 10h teletype
        lodsb
        or al, al
        jz .d
        mov ah, 0Eh
        int 10h
        jmp puts
.d:     ret

; shadow_ptr: BX = offset of (row, col) in the shadow buffer
shadow_ptr:
        push ax
        mov al, [row]
        mov ah, COLS
        mul ah
        add al, [col]
        adc ah, 0
        shl ax, 1
        mov bx, ax
        pop ax
        ret

; line_off: AX = row -> DI = frame-buffer offset of the cell row's top line
row_top:
        push dx
        xor ah, ah
        mov dx, CELLH
        mul dx
        add ax, TOPLINE
        mov dx, 80
        mul dx
        mov di, ax
        pop dx
        ret

; put_cell: draw AL with attribute AH at (row, col), store in the shadow
put_cell:
        push ax
        push bx
        push cx
        push dx
        push si
        push di
        push es
        call shadow_ptr
        mov [shadow+bx], ax
        cmp byte [gfx_on], 0
        jne .done
        ; inverse when the background is brighter than the foreground
        mov dl, ah
        and dl, 07h
        mov dh, ah
        shr dh, 4
        and dh, 07h
        xor bl, bl
        cmp dh, dl
        jbe .norm
        mov bl, 0FFh
.norm:  mov [inv], bl
        ; glyph address: 20h-7Eh from the ROM font (bottom line first;
        ; afont here on an ICON2),
        ; 80h-AFh from xfont here (accented letters, top line first)
        mov dx, -1              ; DX = step through the glyph's bytes
        cmp al, 80h
        jb .rom
        cmp al, 0B0h
        jae .blank
        sub al, 80h
        xor ah, ah
        mov si, ax
        shl si, 3
        add si, ax
        add si, xfont
        mov dx, 1
        mov bx, cs
        jmp .draw
.rom:   sub al, 20h
        jae .pick
.blank: xor al, al
.pick:  cmp byte [icon2], 0     ; the ICON2 ROM has no text font: use afont
        je .rom1
        xor ah, ah
        mov si, ax
        shl si, 3
        add si, ax
        add si, afont
        mov dx, 1
        mov bx, cs
        jmp .draw
.rom1:  cmp al, 5Fh
        jb .g
        xor al, al
.g:     xor ah, ah
        mov si, ax
        shl si, 1
        mov cx, si
        shl si, 2
        add si, cx
        add si, FONTOFF+9       ; top row of the glyph (byte 9)
        mov bx, FONTSEG
.draw:  mov al, [row]
        call row_top
        mov al, [col]
        xor ah, ah
        add di, ax
        mov ax, [cs:vidseg]
        mov es, ax
        mov cx, CELLH           ; nine lines, top to bottom
        mov ah, [inv]
        push ds
        mov ds, bx
.l:     mov al, [si]
        xor al, ah
        mov [es:di], al
        add si, dx
        add di, 80
        loop .l
        pop ds
.done:  pop es
        pop di
        pop si
        pop dx
        pop cx
        pop bx
        pop ax
        ret

; software cursor: invert the bottom scan line of the cell
cur_toggle:
        cmp byte [gfx_on], 0
        jne .r
        push ax
        push di
        push es
        mov al, [row]
        call row_top
        mov al, [col]
        xor ah, ah
        add di, ax
        add di, (CELLH-1)*80
        mov ax, [cs:vidseg]
        mov es, ax
        xor byte [es:di], 0FFh
        pop es
        pop di
        pop ax
.r:     ret
cur_show:
        cmp byte [cur_on], 0
        jne .r
        call cur_toggle
        mov byte [cur_on], 1
.r:     ret
cur_hide:
        cmp byte [cur_on], 0
        je .r
        call cur_toggle
        mov byte [cur_on], 0
.r:     ret

; vid_text: show page 1 in 640x240x1 with the console colours, redraw every cell
vid_text:
        push ax
        push cx
        push dx
        push di
        push es
        mov byte [gfx_on], 0
        call vid_hw
        call pal_text
        mov ax, [cs:vidseg]
        mov es, ax
        xor di, di
        xor ax, ax
        mov cx, 19200/2
        rep stosw
        push word [row]
        mov byte [row], 0
.r:     mov byte [col], 0
.c:     push bx
        call shadow_ptr
        mov ax, [shadow+bx]
        pop bx
        call put_cell
        inc byte [col]
        cmp byte [col], COLS
        jb .c
        inc byte [row]
        cmp byte [row], ROWS
        jb .r
        pop word [row]
        mov byte [cur_on], 0
        pop es
        pop di
        pop dx
        pop cx
        pop ax
        ret

; vid_hw: show page 1 in 640x240x1
vid_hw:
        push ax
        push dx
        cmp byte [cs:icon2], 0
        je .icon
        mov dx, 0F708h          ; ICON2: the page's header (palette) segment
        mov ax, [cs:vidseg]
        sub ax, 2
        out dx, ax
        mov dx, 0F700h          ; mode 0 (640x240x1), picture on
        mov al, 20h
        out dx, al
        jmp .r
.icon:  mov dx, 0F983h          ; 640x240x1, page 1, Microwire idle
        mov al, 0F7h
        out dx, al
.r:     pop dx
        pop ax
        ret

; mem_init: the frame buffer, the memory for the OS and the COM9026 RAM, from
; NVRAM word 0 (the ROM set the machine up from it). DS = CS.
mem_init:
        push ax
        push bx
        push cx
        push dx
        push si
        cmp byte [icon2], 0
        je .icon
        mov word [arcseg], 0F780h       ; ICON2: the ICON's map; its own COM9026
        mov byte [arc_sh], 0
        mov word [arc_st], 0F7EEh
        mov word [arc_cmd], 0F7EFh
        mov word [xmem], 8000h          ; RAM up to the COM9026's at F7800
        mov word [xmem+2], 0F700h
        jmp .r
.icon:  call nv_word0
        cmp ax, 0FFFFh
        je .r                   ; no answer: keep the 512 KB layout
        mov dx, ax
        mov bx, ax              ; bits 0-1: the frame buffer's bank
        and bx, 3
        shl bx, 1
        mov ax, [vid_opt+bx]
        mov [vidseg], ax
        sub ax, 800h            ; the OS ends below page 2 and this BIOS
        shr ax, 6
        cmp ax, MEMKB_MAX
        jbe .kb
        mov ax, MEMKB_MAX
.kb:    mov [memkb], ax
        and dx, 0C00h           ; 1 MB card, network RAM on the mid-range
        cmp dx, 0400h           ; chip selects: it is block MCS3
        jne .r
        mov dx, 0FFA6h          ; MMCS: base of the mid-range block
        in ax, dx
        and ax, 0FE00h
        mov si, ax
        mov dx, 0FFA8h          ; MPCS bits 8-14: its total size in 8 KB
        in ax, dx               ; units; MCS0-3 are its quarters
        mov al, ah
        and ax, 7Fh
        shl ax, 7               ; a quarter, in paragraphs
        mov bx, ax
        shl ax, 1
        add ax, bx
        add ax, si
        mov [arcseg], ax        ; MCS3
        add ax, bx              ; the block's end
        ; the card's RAM: from 80000 (above the mid-range block when that
        ; is there) up to the boot ROM's block (UMCS) or the mid-range
        ; block above, 64 KB at a time while it answers like RAM
        mov dx, 0FFA0h          ; UMCS
        push ax
        in ax, dx
        and ax, 0FFC0h
        mov cx, ax
        pop ax
        cmp si, 8000h
        jbe .below
        cmp si, cx              ; the mid-range block is above 80000
        jae .lo
        mov cx, si
.lo:    mov ax, 8000h
        jmp .st
.below: cmp ax, 8000h
        jb .lo
.st:    mov [xmem+4], ax
        push es
.pr:    cmp ax, cx
        jae .lim
        mov es, ax
        mov word [es:0], 0A55Ah
        cmp word [es:0], 0A55Ah
        jne .pe
        mov word [es:0], 05AA5h
        cmp word [es:0], 05AA5h
        jne .pe
        add ax, 1000h
        jnc .pr
.lim:   mov ax, cx
.pe:    pop es
        mov [xmem+6], ax
        mov ax, [vidseg]        ; and between page 1 and this BIOS
        add ax, 19200/16
        mov [xmem], ax
        mov word [xmem+2], BIOSSEG
.r:     pop si
        pop dx
        pop cx
        pop bx
        pop ax
        ret

vid_opt dw 3ABAh, 5ABAh, 7ABAh, 1ABAh   ; page 1 for memory options 0-3

; nv_word0: AX = NVRAM word 0, read over Microwire (NVRAM = PPI A port B
; bits 7-5 = 100; PC0 data in, PC1 clock, F985 bit 6 data out)
nv_word0:
        push bx
        push cx
        push dx
        mov dx, 0F987h
        mov al, 2               ; clock low
        out dx, al
        xor al, al              ; data low
        out dx, al
        mov dx, 0F983h
        mov al, 97h             ; select the NVRAM
        out dx, al
        mov bx, 0180h           ; 0, start bit, READ (10), address 0: 10 bits
        mov cx, 10
.c:     mov dx, 0F987h
        xor al, al
        test bx, 200h
        jz .d
        inc al
.d:     out dx, al
        mov al, 3
        out dx, al
        mov al, 2
        out dx, al
        shl bx, 1
        loop .c
        xor bx, bx
        mov cx, 16
.b:     mov dx, 0F987h
        mov al, 3
        out dx, al
        mov al, 2
        out dx, al
        mov dx, 0F985h
        in al, dx
        shl al, 2               ; bit 6 -> CF
        rcl bx, 1
        loop .b
        mov dx, 0F983h
        mov al, 0F7h            ; deselect
        out dx, al
        mov ax, bx
        pop dx
        pop cx
        pop bx
        ret

; pal_text: palette for the text console: pixel 0 dark blue, pixel 1 white
pal_text:
        push ax
        push dx
        cmp byte [cs:icon2], 0
        je .icon
        push es                 ; ICON2: words 0BGRh in the page's header
        mov ax, [cs:vidseg]
        sub ax, 2
        mov es, ax
        mov word [es:0], 0B000h ; dark blue
        mov word [es:2], 0FFF0h ; white
        pop es
        pop dx
        pop ax
        ret
.icon:  mov dx, 0F900h
        mov al, 4
        out dx, al
        mov dx, 0F902h
        mov al, 0Fh
        out dx, al
        mov dx, 0F904h
        mov al, 4
        out dx, al
        mov dx, 0F906h
        mov al, 0Fh
        out dx, al
        pop dx
        pop ax
        ret

vid_cls:
        push ax
        push cx
        push di
        push es
        cmp byte [gfx_on], 0
        jne .sh
        mov ax, [cs:vidseg]
        mov es, ax
        xor di, di
        xor ax, ax
        mov cx, 19200/2
        rep stosw
.sh:    push cs
        pop es
        mov di, shadow
        mov ax, 0720h
        mov cx, ROWS*COLS
        rep stosw
        mov byte [row], 0
        mov byte [col], 0
        mov byte [cur_on], 0
        pop es
        pop di
        pop cx
        pop ax
        ret

; scroll_up / scroll_down: AL lines (0 or more than the window = clear),
; BH fill attribute, CH,CL = top row,left col; DH,DL = bottom row,right col
scroll_up:
        push ax
        push bx
        push cx
        push dx
        call win_setup
        mov cl, [w_top]
.u1:    mov al, cl
        add al, [w_lines]
        cmp al, [w_bot]
        ja .u2
        call copy_row           ; row AL -> row CL
        inc cl
        jmp .u1
.u2:    cmp cl, [w_bot]
        ja .u3
        call clear_row
        inc cl
        jmp .u2
.u3:    pop dx
        pop cx
        pop bx
        pop ax
        ret

scroll_down:
        push ax
        push bx
        push cx
        push dx
        call win_setup
        mov cl, [w_bot]
.d1:    mov al, cl
        sub al, [w_lines]
        jb .d2
        cmp al, [w_top]
        jl .d2
        call copy_row
        dec cl
        jmp .d1
.d2:    cmp cl, [w_top]
        jl .d3
        call clear_row
        dec cl
        jmp .d2
.d3:    pop dx
        pop cx
        pop bx
        pop ax
        ret

win_setup:
        cmp dh, ROWS-1
        jbe .a
        mov dh, ROWS-1
.a:     cmp dl, COLS-1
        jbe .b
        mov dl, COLS-1
.b:     mov [w_top], ch
        mov [w_left], cl
        mov [w_bot], dh
        mov [w_right], dl
        mov [w_attr], bh
        mov ah, dh
        sub ah, ch
        inc ah                  ; rows in the window
        or al, al
        jz .all
        cmp al, ah
        jbe .n
.all:   mov al, ah
.n:     mov [w_lines], al
        ret

; copy_row: text row AL -> row CL, columns w_left..w_right (pixels + shadow)
copy_row:
        push ax
        push bx
        push cx
        push dx
        push si
        push di
        push es
        push ds
        mov dl, cl              ; dest row
        mov dh, al              ; source row
        ; shadow
        push cs
        pop es
        mov al, dh
        mov ah, COLS
        mul ah
        add al, [w_left]
        adc ah, 0
        shl ax, 1
        mov si, ax
        add si, shadow
        mov al, dl
        mov ah, COLS
        mul ah
        add al, [w_left]
        adc ah, 0
        shl ax, 1
        mov di, ax
        add di, shadow
        mov cl, [w_right]
        sub cl, [w_left]
        inc cl
        xor ch, ch
        mov bx, cx              ; width in bytes (pixels)
        rep movsw
        cmp byte [gfx_on], 0
        jne .done
        ; pixels
        mov al, dh
        call row_top
        mov si, di
        mov al, dl
        call row_top
        mov al, [w_left]
        xor ah, ah
        add si, ax
        add di, ax
        mov ax, [cs:vidseg]
        mov es, ax
        mov ds, ax
        mov dx, CELLH
.ln:    mov cx, bx
        push si
        push di
        rep movsb
        pop di
        pop si
        add si, 80
        add di, 80
        dec dx
        jnz .ln
.done:  pop ds
        pop es
        pop di
        pop si
        pop dx
        pop cx
        pop bx
        pop ax
        ret

; clear_row: text row CL, columns w_left..w_right, with w_attr
clear_row:
        push ax
        push bx
        push cx
        push dx
        push di
        push es
        push cs
        pop es
        mov al, cl
        mov ah, COLS
        mul ah
        add al, [w_left]
        adc ah, 0
        shl ax, 1
        mov di, ax
        add di, shadow
        mov dl, cl
        mov cl, [w_right]
        sub cl, [w_left]
        inc cl
        xor ch, ch
        mov bx, cx
        mov ah, [w_attr]
        mov al, ' '
        rep stosw
        cmp byte [gfx_on], 0
        jne .done
        ; background: inverse attribute fills with ones
        mov ah, [w_attr]
        mov dh, ah
        shr dh, 4
        and dh, 7
        and ah, 7
        xor al, al
        cmp dh, ah
        jbe .z
        mov al, 0FFh
.z:     push ax
        mov al, dl
        call row_top
        mov al, [w_left]
        xor ah, ah
        add di, ax
        mov ax, [cs:vidseg]
        mov es, ax
        pop ax
        mov dx, CELLH
.ln:    mov cx, bx
        push di
        rep stosb
        pop di
        add di, 80
        dec dx
        jnz .ln
.done:  pop es
        pop di
        pop dx
        pop cx
        pop bx
        pop ax
        ret

; ======================================================================
; keyboard tables, indexed by ICON key number 00-66h

; ASCII, unshifted
normtab:
        db 0
        db 1Bh,'1','2','3','4','5','6','7'      ; 01-08
        db '8','9','0','-','=','`',08h,0        ; 09-10
        db 09h,'q','w','e','r','t','y','u'      ; 11-18
        db 'i','o','p',82h,87h,0,'[',']'        ; 19-20 (1C e acute, 1D c cedilla)
        db 0,'a','s','d','f','g','h','j'        ; 21-28
        db 'k','l',';',27h,0Dh,0,0,0            ; 29-30
        db 'z','x','c','v','b','n','m',','      ; 31-38
        db '.','/',0,0AFh,0,13h,0,' '           ; 39-40 (3C angle quote, 3E PAUSE = Ctrl-S)
        db 0,7Fh,'\',0,0,0,0,0                  ; 41-48
        db 0,0,0,0,0,0,0,0                      ; 49-50
        db 0,0,0,'/','*','+','7','8'            ; 51-58
        db '9','-','4','5','6',',','1','2'      ; 59-60
        db '3',0Dh,'0','0','.',0Dh              ; 61-66
; ASCII, shifted
shifttab:
        db 0
        db 1Bh,'!','@','#','$','%','^','&'      ; 01-08
        db '*','(',')','_','+','~',08h,0        ; 09-10
        db 09h,'Q','W','E','R','T','Y','U'      ; 11-18
        db 'I','O','P',90h,80h,0,'{','}'        ; 19-20
        db 0,'A','S','D','F','G','H','J'        ; 21-28
        db 'K','L',':','"',0Dh,0,0,0            ; 29-30
        db 'Z','X','C','V','B','N','M','<'      ; 31-38
        db '>','?',0,0AEh,0,13h,0,' '           ; 39-40
        db 0,7Fh,'|',0,0,0,0,0                  ; 41-48
        db 0,0,0,0,0,0,0,0                      ; 49-50
        db 0,0,0,'/','*','+','7','8'            ; 51-58
        db '9','-','4','5','6',',','1','2'      ; 59-60
        db '3',0Dh,'0','0','.',0Dh              ; 61-66
; PC scan codes (AH); F1-F10 have ASCII 0 so programs see them as specials
scantab:
        db 0
        db 01h,02h,03h,04h,05h,06h,07h,08h      ; 01-08
        db 09h,0Ah,0Bh,0Ch,0Dh,29h,0Eh,0        ; 09-10
        db 0Fh,10h,11h,12h,13h,14h,15h,16h      ; 11-18
        db 17h,18h,19h,0,0,0,1Ah,1Bh            ; 19-20
        db 0,1Eh,1Fh,20h,21h,22h,23h,24h        ; 21-28
        db 25h,26h,27h,28h,1Ch,0,0,0            ; 29-30
        db 2Ch,2Dh,2Eh,2Fh,30h,31h,32h,33h      ; 31-38
        db 34h,35h,0,0,0E0h,0,0,39h             ; 39-40 (3D HELP)
        db 0,53h,2Bh,0E0h,0E1h,0E3h,3Bh,3Ch     ; 41-48 (44 HELP, 45 ACTION left,
                                                ;  46 trackball key, 47,48 = F1,F2)
        db 3Dh,3Eh,3Fh,40h,41h,42h,43h,44h      ; 49-50 (F3-F10)
        db 0E4h,0E2h,47h,35h,37h,4Eh,47h,48h    ; 51-58 (51 trackball key, 52 ACTION right)
        db 49h,4Ah,4Bh,4Ch,4Dh,33h,4Fh,50h      ; 59-60
        db 51h,1Ch,52h,52h,53h,1Ch              ; 61-66
; keypad 53h-66h with CURSOR LOCK: PC scan code of the cursor key, 0 = normal
padscan:
        db 47h,0,0,0                            ; 53 CLR=Home, 54-56
        db 0,0,0,0                              ; 57-5A
        db 0,48h,0,0                            ; 5B, 5C Up, 5D, 5E
        db 4Bh,50h,4Dh,0                        ; 5F Left, 60 Down, 61 Right, 62
        db 52h,52h,53h,0                        ; 63-64 Ins, 65 Del, 66
; dead-key accents: 1 circumflex, 2 diaeresis, 3 grave, 4 acute
accchr  db '^', '"', '`', 27h                   ; the accent alone (dead key, space)
comptab:                                        ; accent, letter, CP437 code
        db 1,'a',83h, 1,'e',88h, 1,'i',8Ch, 1,'o',93h, 1,'u',96h
        db 2,'a',84h, 2,'e',89h, 2,'i',8Bh, 2,'o',94h, 2,'u',81h, 2,'y',98h
        db 2,'A',8Eh, 2,'O',99h, 2,'U',9Ah
        db 3,'a',85h, 3,'e',8Ah, 3,'i',8Dh, 3,'o',95h, 3,'u',97h
        db 4,'a',0A0h, 4,'e',82h, 4,'i',0A1h, 4,'o',0A2h, 4,'u',0A3h, 4,'E',90h
        db 0
; glyphs for CP437 80h-AFh (the ICON keyboard's accented letters), 9 bytes
; each, top line first, bit 0 = leftmost pixel. Made by gen-xfont.ps1.
xfont:
%include "xfont.inc"
; characters 20h-7Fh for the ICON2, whose ROM has no text font (gen-afont.ps1)
afont:
%include "afont.inc"

%ifdef NET
; ======================================================================
; ICONNET disk client: the workstation's drives live on the fileserver,
; served by netbootd (os/netboot/PROTOCOL.md). COM9026 ARCNET controller:
; buffer RAM byte n at arcseg:(n << arc_sh) (D800:2n on a 512 KB ICON; see
; mem_init); TX from page 0, RX into page 1.
RXP     equ 200h                ; page 1, as a RAM byte number
NP_HDR  equ 12                  ; 'IN' op status seq drive lba32 half rsvd
pkt     equ secbuf              ; outgoing packet is built here
rxbuf   equ secbuf+400h         ; a reply, copied out of the COM9026 RAM

; arc_rb / arc_wb: AL = / := COM9026 RAM byte BX. ES = arcseg. Keep registers.
arc_rb: push bx
        push cx
        mov cl, [arc_sh]
        shl bx, cl
        mov al, [es:bx]
        pop cx
        pop bx
        ret
arc_wb: push bx
        push cx
        mov cl, [arc_sh]
        shl bx, cl
        mov [es:bx], al
        pop cx
        pop bx
        ret

; net_init: take over the controller and ask the server for our drives
net_init:
        mov dx, [arc_cmd]
        mov al, 01h             ; disable transmitter
        out dx, al
        mov al, 02h             ; disable receiver
        out dx, al
        mov al, 0Dh             ; long packets too
        out dx, al
        mov al, 1Eh             ; clear POR and RECON
        out dx, al
        mov dx, [arc_st]
        xor al, al
        out dx, al              ; no interrupts: we poll
        mov si, msg_ask
        call puts
        mov byte [net_wait_n], 20       ; a new workstation's disks are being
.info:  mov byte [pkt+2], 1             ; copied: be patient (minutes)
        mov byte [pkt+5], 0
        mov word [pkt+6], 0
        mov word [pkt+8], 0
        mov word [pkt+10], 0
        mov cx, NP_HDR
        call net_xfer
        jnc .got
        mov al, '.'
        call net_putc
        dec byte [net_wait_n]
        jnz .info
        stc
        ret
.got:   mov al, 0Dh
        call net_putc
        mov al, 0Ah
        call net_putc
        push ds
        pop es
        add bx, NP_HDR          ; A: then C: (12 bytes each, as drv_a+1)
        mov di, drv_a+1
        mov cx, 24
.cp:    mov al, [bx]
        stosb
        inc bx
        cmp di, drv_a+13
        jne .nx
        mov di, drv_c+1
.nx:    loop .cp
        cmp word [drv_a+D_TOTAL], 0     ; no diskette image for this node:
        jne .noshr                      ; A: is the LEXICON's diskette drive
        mov byte [fd_real], 1
        mov word [drv_a+D_TOTAL], FD_TOTAL
        mov word [drv_a+D_CYLS], FD_CYLS
        mov word [drv_a+D_HEADS], FD_HEADS | FD_SPT<<8
.noshr:
        mov al, [bx]            ; boot drive
        mov [boot_drive], al
        mov al, [bx+1]          ; date (BCD), kept as INT 1Ah 04 returns it:
        mov [net_date+1], al    ; CH = century, CL = year,
        mov al, [bx+2]
        mov [net_date], al
        mov al, [bx+3]          ; DH = month, DL = day
        mov [net_date+3], al
        mov al, [bx+4]
        mov [net_date+2], al
        add bx, 5
        mov al, [bx]            ; hours, minutes, seconds (BCD)
        call bcd2bin
        mov ah, 0
        mov cx, 60
        mul cx
        mov si, ax
        mov al, [bx+1]
        call bcd2bin
        mov ah, 0
        add ax, si
        mul cx                  ; DX:AX = (h*60 + m)*60
        push dx
        push ax
        mov al, [bx+2]
        call bcd2bin
        mov ah, 0
        pop si
        pop dx
        add ax, si
        adc dx, 0
        mov [net_tbase], ax
        mov [net_tbase+2], dx
        cli
        mov ax, [ticks]
        mov dx, [ticks+2]
        sti
        mov [net_t0], ax
        mov [net_t0+2], dx
        mov al, [drv_a+D_SPT]   ; diskette parameter table: sectors per track
        mov [ddpt+4], al
        clc
.r:     ret

net_putc:                       ; AL through INT 10h, all registers kept
        push ax
        push bx
        mov ah, 0Eh
        int 10h
        pop bx
        pop ax
        ret

; bcd2bin: AL (BCD) -> AL
bcd2bin:
        push cx
        mov ah, al
        shr ah, 4
        and al, 0Fh
        mov cl, al
        mov al, 10
        mul ah
        add al, cl
        pop cx
        ret

; net_time: CH:CL:DH = hours:minutes:seconds (BCD) from the server's time at
; boot plus the ticks since
net_time:
        push bx
        push si
        cli
        mov ax, [ticks]
        mov dx, [ticks+2]
        sti
        sub ax, [net_t0]
        sbb dx, [net_t0+2]
        mov cx, 100
        call div32              ; DX:AX = seconds since boot
        add ax, [net_tbase]
        adc dx, [net_tbase+2]
        mov cx, 60
        call div32
        mov si, bx              ; seconds
        call div32
        push bx                 ; minutes
        mov cx, 24
        call div32              ; BX = hours
        mov ax, bx
        aam
        shl ah, 4
        or al, ah
        mov ch, al
        pop ax
        aam
        shl ah, 4
        or al, ah
        mov cl, al
        mov ax, si
        aam
        shl ah, 4
        or al, ah
        mov dh, al
        xor dl, dl
        pop si
        pop bx
        ret

; div32: DX:AX / CX -> DX:AX quotient, BX remainder
div32:
        push ax
        mov ax, dx
        xor dx, dx
        div cx
        mov bx, ax
        pop ax
        div cx
        xchg bx, dx             ; BX = remainder, DX = high quotient
        ret

; net_sector: one sector at DX:AX of the drive SI points at, read into or
; written from rw_seg:rw_off (rw_cmd 02h/03h), as two 256-byte halves
net_sector:
        push ax
        push bx
        push cx
        push dx
        push si
        push di
        push es
        mov [pkt+6], ax
        mov [pkt+8], dx
        mov al, [si+D_ID]
        mov [pkt+5], al
        mov al, 2               ; READ
        cmp byte [rw_cmd], 03h
        jne .op
        mov al, 3               ; WRITE
.op:    mov [pkt+2], al
        mov word [pkt+10], 0
.half:  cmp byte [pkt+2], 3
        jne .send
        push ds                 ; write: data into the packet
        mov si, [rw_off]
        cmp byte [pkt+10], 0
        je .w0
        add si, 256
.w0:    mov di, pkt+NP_HDR
        push ds
        pop es
        mov ds, [rw_seg]
        mov cx, 128
        rep movsw
        pop ds
        mov cx, NP_HDR+256
        jmp .x
.send:  mov cx, NP_HDR
.x:     call net_xfer
        jc .out
        cmp byte [pkt+2], 2
        jne .nh
        mov di, [rw_off]        ; read: data out of the reply
        cmp byte [pkt+10], 0
        je .r0
        add di, 256
.r0:    mov es, [rw_seg]
        lea si, [bx+NP_HDR]
        mov cx, 128
        rep movsw
.nh:    inc byte [pkt+10]
        cmp byte [pkt+10], 2
        jb .half
        clc
.out:   pop es
        pop di
        pop si
        pop dx
        pop cx
        pop bx
        pop ax
        ret

; net_fd: take (AH = 60h) or give back (61h) the LEXICON's diskette drive.
; When it is taken, A: gets the geometry of the diskette that is in it.
; CF and AH = INT 13h status on failure. DS = CS.
net_fd:
        push bx
        push cx
        push si
        push di
        push es
        and ah, 1
        xor ah, 1
        mov byte [pkt+2], 5     ; DISKETTE
        mov [pkt+5], ah         ; 1 take, 0 give back
        xor cx, cx
        mov [pkt+6], cx
        mov [pkt+8], cx
        mov [pkt+10], cx
        mov cx, NP_HDR
        call net_xfer
        jc .err
        cmp byte [pkt+5], 1
        clc
        jne .out
        push ds
        pop es
        lea si, [bx+NP_HDR]
        mov di, drv_a+1
        mov cx, 12
        rep movsb
        clc
        jmp .out
.err:   mov al, [net_err]
        mov ah, 0B3h            ; volume in use
        cmp al, 7
        je .e
        mov ah, 01h             ; the server doesn't know this
        cmp al, 1
        je .e
        mov ah, 80h             ; no diskette, or no answer
.e:     stc
.out:   pop es
        pop di
        pop si
        pop cx
        pop bx
        ret

; net_print: INT 10h AX=4006h (see there). AX = status. DS = CS.
net_print:
        xor ax, ax
        cmp bl, 2
        jae .q
        push bx
        push cx
        push si
        push di
        mov byte [pkt+2], 4     ; PRINT
        mov [pkt+5], bl
        mov [pkt+6], si
        mov [pkt+8], dx
        mov [pkt+10], cx
        or bl, bl
        mov cx, NP_HDR
        jnz .x
        mov cx, [pkt+10]
        cmp cx, 256
        ja .bad
        push ds
        push es
        push es
        push ds
        pop es
        pop ds
        mov si, di
        mov di, pkt+NP_HDR
        rep movsb
        pop es
        pop ds
        mov cx, NP_HDR+256      ; always a long packet
.x:     call net_xfer
        mov al, 0
        jnc .r
        mov al, [net_err]
        jmp .r
.bad:   mov al, 1
.r:     xor ah, ah
        pop di
        pop si
        pop cx
        pop bx
.q:     ret

; net_req: INT 10h AX=4007h (see there). AX = status. DS = CS.
net_req:
        push bx
        push cx
        push si
        push di
        mov ax, 1
        cmp cx, NP_HDR
        jb .r
        cmp cx, NP_HDR+256
        ja .r
        push ds                 ; the request into pkt
        push es
        push es
        push ds
        pop es
        pop ds
        mov si, di
        mov di, pkt
        push cx
        rep movsb
        pop cx
        pop es
        pop ds
        call net_xfer
        mov al, [net_err]       ; 0 if it went well
        xor ah, ah
        pop di
        push di
        mov si, bx              ; the reply to the caller
        mov cx, (NP_HDR+256)/2
        rep movsw
.r:     pop di
        pop si
        pop cx
        pop bx
        ret

; net_xfer: send the CX-byte request at pkt to the server and wait for its
; reply. Returns BX = rxbuf (the reply, from its first data byte), CF on failure
; (net_err = the server's status, or 0FFh: no answer).
net_xfer:
        push ax
        push cx
        push dx
        push si
        push di
        push es
        mov word [pkt], 'IN'
        mov byte [pkt+3], 0
        inc byte [net_seq]
        mov al, [net_seq]
        mov [pkt+4], al
        mov byte [net_try], 8
        mov byte [net_err], 0FFh
        mov es, [arcseg]
.again: mov dx, [arc_cmd]
        mov al, 02h             ; receiver off, then on into page 1
        out dx, al
        mov al, 0Ch
        out dx, al
        mov al, [srv_node]      ; TX page 0: DID, counts, data at the end
        mov bx, 1
        call arc_wb
        mov ax, 256             ; short packet: COUNT = 256 - N at [2]
        sub ax, cx
        cmp cx, 253
        jbe .short
        push ax                 ; long: 0 at [2], COUNT = 512 - N at [3]
        xor al, al
        mov bx, 2
        call arc_wb
        pop ax
        mov ax, 512
        sub ax, cx
        mov bx, 3
        call arc_wb
        jmp .fill
.short: mov bx, 2
        call arc_wb
.fill:  mov bx, ax
        mov si, pkt
        push cx
.f:     lodsb
        call arc_wb
        inc bx
        loop .f
        pop cx
        mov dx, [arc_cmd]
        mov al, 03h             ; transmit from page 0
        out dx, al
        mov ah, 01h             ; wait for TA (1 s)
        mov bx, 100
        call net_wait
        jc .retry
        test al, 02h            ; TMA: the server took it
        jz .retry
.wrx:   mov ah, 80h             ; wait for a packet (2 s)
        mov bx, 200
        call net_wait
        jc .retry
        mov bx, RXP             ; SID
        call arc_rb
        cmp al, [srv_node]
        jne .rearm
        mov bx, RXP+2           ; short: data from [2]; long: from [3]
        call arc_rb
        or al, al
        jnz .start
        mov bx, RXP+3
        call arc_rb
.start: xor ah, ah
        add ax, RXP
        mov bx, ax              ; copy the data to the page's end into rxbuf
        mov di, rxbuf
.cp:    call arc_rb
        mov [di], al
        inc di
        inc bx
        cmp bx, RXP+200h
        jb .cp
        mov bx, rxbuf
        cmp word [bx], 'IN'
        jne .rearm
        mov al, [pkt+2]
        or al, 80h
        cmp [bx+2], al          ; op | 80h
        jne .rearm
        mov al, [net_seq]
        cmp [bx+4], al          ; seq
        jne .rearm
        mov al, [bx+3]          ; status
        mov [net_err], al
        or al, al
        jnz .fail
        clc
        jmp .done
.rearm: mov dx, [arc_cmd]
        mov al, 0Ch
        out dx, al
        jmp .wrx
.retry: mov dx, [arc_cmd]
        mov al, 01h             ; cancel a transmit still waiting
        out dx, al
        dec byte [net_try]
        jnz .again
.fail:  mov dx, [arc_cmd]
        mov al, 01h
        out dx, al
        stc
.done:  pop es
        pop di
        pop si
        pop dx
        pop cx
        pop ax
        ret

; net_wait: until status & AH, for at most BX ticks. AL = status; CF on timeout
net_wait:
        push cx
        push dx
        mov cx, [ticks]
        mov dx, [arc_st]
.w:     in al, dx
        test al, ah
        jnz .ok
        push ax
        mov ax, [ticks]
        sub ax, cx
        cmp ax, bx
        pop ax
        jb .w
        stc
        jmp .r
.ok:    clc
.r:     pop dx
        pop cx
        ret

; ======================================================================
; The CD-ROM drive of an ICON2 with the I/O card: a SCSI drive behind the
; card's WD33C93 controller (F000 = address register / auxiliary status,
; F002 = the register it selects; docs/icon2_hardware.md in icon-emu).
; The BIOS drives it by programmed I/O and polling, one phase at a time,
; and shows the disc as hard disk 81h with 512-byte sectors (four to each
; 2048-byte CD block), read only. The last block read is kept in cdbuf.
SCSI_A  equ 0F000h
SCSI_D  equ 0F002h
CD_HEADS equ 64                 ; 64 x 32 sectors: 1 MB a cylinder, so a
CD_SPT  equ 32                  ; 1 GB disc stays within cylinder 1023

; sc_wr: register AH := AL.  sc_rd: AL := register AH.
sc_wr:  push dx
        push ax
        mov dx, SCSI_A
        mov al, ah
        out dx, al
        pop ax
        mov dx, SCSI_D
        out dx, al
        pop dx
        ret
sc_rd:  push dx
        mov dx, SCSI_A
        mov al, ah
        out dx, al
        mov dx, SCSI_D
        in al, dx
        pop dx
        ret

; sc_aux: wait until the auxiliary status has AH's bits or an interrupt
; (bit 7), for at most [sc_tmo] ticks. AL = the status; CF on timeout.
sc_aux: push cx
        push dx
        mov cx, [ticks]
        mov dx, SCSI_A
.w:     in al, dx
        test al, ah
        jnz .ok
        test al, 80h
        jnz .ok
        push ax
        mov ax, [ticks]
        sub ax, cx
        cmp ax, [sc_tmo]
        pop ax
        jb .w
        stc
        jmp .r
.ok:    clc
.r:     pop dx
        pop cx
        ret

; sc_int: wait for the controller's interrupt; AL = its SCSI status
; (register 17h, which reading clears). CF on timeout.
sc_int: mov ah, 80h
        call sc_aux
        jc .r
        mov ah, 17h
        call sc_rd
        clc
.r:     ret

; sc_count: the transfer count registers (12h-14h) := BX
sc_count:
        push ax
        mov ax, 1200h
        call sc_wr
        mov ah, 13h
        mov al, bh
        call sc_wr
        mov ah, 14h
        mov al, bl
        call sc_wr
        pop ax
        ret

; sc_byte: one byte of the status or message-in phase -> AL. CF on timeout.
sc_byte:
        mov bx, 1
        call sc_count
        mov ax, 18A0h           ; transfer info, a single byte
        call sc_wr
        mov ah, 01h
        call sc_aux
        jc .r
        test al, 01h
        jz .no
        mov ah, 19h
        call sc_rd
        clc
        ret
.no:    stc
.r:     ret

; sc_cmd: run the command at DS:SI (CL bytes) on target [cd_id]; what it
; sends (at most 2048 bytes) goes to cdbuf. AL = its status byte (0 good,
; 2 check condition); CF if the target didn't answer or the bus misbehaved.
sc_cmd: push bx
        push cx
        push dx
        push si
        push di
        push bp
        push es
        push ds
        pop es
        mov di, cdbuf
        mov bp, 2048            ; room left in cdbuf
        mov byte [sc_stat], 0FFh
        mov ah, 15h
        mov al, [cd_id]
        call sc_wr
        mov ax, 1806h           ; select (without ATN)
        call sc_wr
.next:  call sc_int
        jc .fail
        cmp al, 85h             ; the target has disconnected: done
        je .done
        cmp al, 11h             ; selected
        je .next
        cmp al, 20h             ; message received, ACK held: let it go
        je .nack
        test al, 08h            ; else a phase the target asks for
        jz .fail                ; (42h: nobody at that ID)
        and al, 07h
        cmp al, 2
        je .cmd
        cmp al, 1
        je .din
        cmp al, 3
        je .stat
        cmp al, 7
        je .msg
        jmp .fail               ; data out: not used here
.nack:  mov ax, 1803h           ; negate ACK
        call sc_wr
        jmp .next
.cmd:   xor bh, bh
        mov bl, cl
        call sc_count
        mov ax, 1820h           ; transfer info
        call sc_wr
        mov dx, SCSI_A
        mov al, 19h
        out dx, al
.cb:    mov ah, 01h
        call sc_aux
        jc .fail
        test al, 01h
        jz .next                ; interrupt: the target took them all
        lodsb
        mov dx, SCSI_D
        out dx, al
        jmp .cb
.din:   mov bx, 2048
        call sc_count
        mov ax, 1820h
        call sc_wr
        mov dx, SCSI_A
        mov al, 19h
        out dx, al
.db:    xor cx, cx              ; poll quickly, then wait with a timeout
.dbf:   in al, dx               ; DX = SCSI_A here
        test al, 81h
        jnz .dbg
        loop .dbf
        mov ah, 01h
        call sc_aux
        jc .fail
.dbg:   test al, 01h
        jz .next                ; interrupt: end of the data
        mov dl, SCSI_D & 0FFh
        in al, dx
        mov dl, SCSI_A & 0FFh
        or bp, bp
        jz .db
        stosb
        dec bp
        jmp .db
.stat:  call sc_byte
        jc .fail
        mov [sc_stat], al
        jmp .next
.msg:   call sc_byte
        jc .fail
        jmp .next
.done:  mov al, [sc_stat]
        clc
        jmp .out
.fail:  stc
.out:   pop es
        pop bp
        pop di
        pop si
        pop dx
        pop cx
        pop bx
        ret

; cd_do: sc_cmd, and up to twice again after a check condition (the drive
; reports a new disc or a reset that way); its sense is read in between.
; CF on failure.
cd_do:  push si
        push cx
        mov byte [cd_try], 3
.t:     call sc_cmd
        jc .r
        or al, al
        jz .r
        push si
        push cx
        mov si, cdb_sense
        mov cl, 6
        call sc_cmd
        pop cx
        pop si
        dec byte [cd_try]
        jnz .t
        stc
.r:     pop cx
        pop si
        ret

; cd_init: find a CD-ROM drive on an ICON2's I/O card and the size of its
; disc. Sets cd_here and drv_cd.
cd_init:
        cmp byte [icon2], 0
        je .no
        mov dx, 0F046h          ; the card probe: FFh on the Video card's board
        in al, dx
        or al, al
        jnz .no
        mov dx, 378h            ; the Disk card's PC printer port echoes
        mov al, 55h
        out dx, al
        in al, dx
        cmp al, 55h
        je .no
        mov word [sc_tmo], 10   ; 0.1 s
        mov ax, 0007h           ; our own SCSI ID: 7
        call sc_wr
        mov ax, 1800h           ; reset the controller
        call sc_wr
        call sc_int
        jc .no
        mov ax, 0220h           ; selection timeout, about 250 ms
        call sc_wr
        mov word [sc_tmo], 500  ; 5 s for a drive to answer a command
        mov byte [cd_id], 0
.id:    mov si, cdb_inq
        mov cl, 6
        call sc_cmd
        jc .nid
        or al, al
        jnz .nid
        mov al, [cdbuf]
        and al, 1Fh
        cmp al, 05h             ; a CD-ROM drive
        je .found
.nid:   inc byte [cd_id]
        cmp byte [cd_id], 7
        jb .id
.no:    ret
.found: mov si, cdb_cap
        mov cl, 10
        call cd_do
        jc .nodisc
        cmp word [cdbuf+4], 0   ; 2048-byte blocks (big-endian)
        jne .nodisc
        cmp word [cdbuf+6], 0008h
        jne .nodisc
        mov ax, [cdbuf+2]       ; the last block + 1
        xchg ah, al
        mov dx, [cdbuf]
        xchg dh, dl
        add ax, 1
        adc dx, 0
        push ax
        push dx
        add ax, 511             ; cylinders of 512 blocks
        adc dx, 0
        mov cx, 9
.sh:    shr dx, 1
        rcr ax, 1
        loop .sh
        mov [drv_cd+D_CYLS], ax
        pop dx
        pop ax
        shl ax, 1               ; four sectors a block
        rcl dx, 1
        shl ax, 1
        rcl dx, 1
        mov [drv_cd+D_TOTAL], ax
        mov [drv_cd+D_TOTAL+2], dx
        mov byte [cd_here], 1
        mov al, [cd_id]
        add [msg_cd_id], al
        mov si, msg_cd
        call puts
        ret
.nodisc:
        mov si, msg_nodisc
        call puts
        ret

; cd_sector: sector DX:AX of the disc to rw_seg:rw_off. CF on error.
cd_sector:
        push ax
        push bx
        push cx
        push dx
        push si
        push di
        push es
        mov bx, ax
        and bx, 3               ; which quarter of the block
        shr dx, 1
        rcr ax, 1
        shr dx, 1
        rcr ax, 1
        cmp ax, [cd_blk]
        jne .read
        cmp dx, [cd_blk+2]
        je .have
.read:  mov word [cd_blk], 0FFFFh       ; cdbuf is about to change
        mov word [cd_blk+2], 0FFFFh
        mov [cdb_read+2], dh    ; READ(10), one block, big-endian address
        mov [cdb_read+3], dl
        mov [cdb_read+4], ah
        mov [cdb_read+5], al
        push ax
        push bx
        push dx
        mov si, cdb_read
        mov cl, 10
        call cd_do
        pop dx
        pop bx
        pop ax
        jc .r
        mov [cd_blk], ax
        mov [cd_blk+2], dx
.have:  mov si, bx
        mov cl, 9
        shl si, cl
        add si, cdbuf
        mov es, [rw_seg]
        mov di, [rw_off]
        mov cx, 256
        rep movsw
        clc
.r:     pop es
        pop di
        pop si
        pop dx
        pop cx
        pop bx
        pop ax
        ret
%endif

; ======================================================================
%ifdef NET
banner  db 'ICON BIOS 0.1 (ICONNET) - PC-style services for the Unisys ICON', 0Dh, 0Ah, 0
msg_ask db 'Asking the fileserver for this workstation', 27h, 's disks...', 0Dh, 0Ah, 0
msg_nonet db 'The fileserver did not answer (is netbootd running?)', 0Dh, 0Ah, 0
%else
banner  db 'ICON BIOS 0.1 - PC-style services for the Unisys ICON', 0Dh, 0Ah
        db 'Booting...', 0Dh, 0Ah, 0
%endif
msg_noboot db 0Dh, 0Ah, 'No bootable system found', 0Dh, 0Ah, 0

; ---- variables ----
row     db 0                    ; row and col adjacent (pushed as a word)
col     db 0
cur_on  db 0
gfx_on  db 0                    ; 1 while a program owns the screen: text goes to the shadow only
inv     db 0
ticks   dd 0
disk_status db 0
icon2   db 0                    ; 1 on an ICON2
vidseg  dw 7ABAh                ; frame buffer page 1 (page 2 is 800h below)
memkb   dw MEMKB_MAX            ; INT 12h
arcseg  dw 0D800h               ; COM9026 RAM
arc_sh  db 1                    ; its byte n is at n << arc_sh
arc_st  dw 0F880h               ; COM9026 status (read) / interrupt mask (write)
arc_cmd dw 0F882h               ; COM9026 command
i2_brk  db 0                    ; ICON2 keyboard: 80h after F0h (a release)
i2_skip db 0                    ; trackball bytes still to come
i2_pkt  db 0                    ; and the packet's code (F1h-F4h)
i2_a    dw 0                    ; the packet's first count, signed
ball_x  dw 0                    ; ICON2 trackball position, counts
ball_y  dw 0                    ; (+ right, + down)
xmem    dw 0, 0, 0, 0           ; RAM beyond INT 12h: two ranges, start and end segments
rw_cmd  db 0
rw_count db 0
rw_done db 0
rw_lba  dd 0
rw_seg  dw 0
rw_off  dw 0
drv_a   db 00h
        dd FD_BASE, FD_TOTAL
        dw FD_CYLS
        db FD_HEADS, FD_SPT
drv_c   db 80h
        dd 0, 0
        dw 0
        db 0, 0
boot_drive db 0
hd_spc  dw 4*17
hd_spt  dw 17
fd_real db 0                    ; 1 if A: is the diskette drive itself
wd_tries db 1                   ; how long to wait for the WD1002, in 1/4 s
hd_first db 0                  ; first sector number: 0 on the WD1002, 1 on an AT disk
kb_flags db 0
kb_dead db 0                    ; accent from a dead key, for the next letter
kb_head dw 0
kb_tail dw 0

w_top   db 0
w_left  db 0
w_bot   db 0
w_right db 0
w_lines db 0
w_attr  db 0
%ifdef NET
srv_node dw 1                   ; the ROM's network loader stores it here
net_seq db 0
net_try db 0
net_err db 0
net_wait_n db 0
net_date dw 0, 0                ; CX, DX as INT 1Ah 04 returns them
net_tbase dd 0                  ; seconds into the day at net_t0
net_t0  dd 0                    ; ticks when the time was fetched
drv_cd  db 81h                  ; the CD-ROM drive (an ICON2 with the I/O card)
        dd 0, 0
        dw 0
        db CD_HEADS, CD_SPT
cd_here db 0                    ; 1 if there is one, with a disc
cd_id   db 0                    ; its SCSI ID
cd_try  db 0
cd_blk  dd 0FFFFFFFFh           ; the CD block in cdbuf
sc_tmo  dw 10                   ; ticks to wait for the controller
sc_stat db 0
cdb_inq   db 12h, 0, 0, 0, 36, 0
cdb_cap   db 25h, 0, 0, 0, 0, 0, 0, 0, 0, 0
cdb_sense db 03h, 0, 0, 0, 18, 0
cdb_read  db 28h, 0, 0, 0, 0, 0, 0, 0, 1, 0
msg_cd  db 'CD-ROM drive at SCSI ID '
msg_cd_id db '0: /dev/hdb', 0Dh, 0Ah, 0
msg_nodisc db 'CD-ROM drive: no disc, or one it can', 27h, 't read', 0Dh, 0Ah, 0
%endif

code_end:
times 2000h-($-$$) db 0   ; pad to 8 KB; fails to assemble if larger

; uninitialised: text shadow, sector buffer and stack, between the two
; frame-buffer pages (page 2 is 2BA0h-769Fh here, page 1 starts at ABA0h)
shadow    equ 7700h
secbuf    equ 8800h
cdbuf     equ 9000h               ; a CD block (2 KB), below the stack
kbuf      equ 9800h               ; keyboard buffer, 128 words
stack_top equ 0AB00h
