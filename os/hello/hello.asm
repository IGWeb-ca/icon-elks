; hello.asm - bare-metal "Hello, ICON" for the Unisys/CEMCORP ICON (80186).
;
; Booted by the Rel 2.11 boot ROM's hard-disk loader: the ROM reads the drive
; record in block 1, loads [+04] blocks starting at 1-based block [+02] to
; 7000:0000, checks that byte 0 is E8 (CALL near) whose target is 58 (POP AX),
; and far-calls it with DS = SS = 7000.
;
; Screen: no text mode. 640x240x1 bitmap in system RAM, 80 bytes per line,
; top line first, LSB = leftmost pixel. Page 1 lives at x:ABA0 where x depends
; on the memory option, so (like the ROM) we draw to 3ABA0, 5ABA0 and 7ABA0.
; Font: the ROM's 8x10 font at F800:3019 + 10*(ch-20h), bottom scan line first.
; Keyboard: PPI A PA7 (port F981 bit 7) = byte pending; read F920, NOT it to get
; the key code (bit 7 = release); write F920 to acknowledge.
;
; Build: nasm -f bin -o hello.bin hello.asm

        cpu 186
        org 0

        call start              ; the ROM wants E8 here and POP AX at the target
        db 'HELLOICN'

start:
        pop ax
        cli
        cld
        push cs
        pop ds
        mov ax, 7000h
        mov ss, ax
        mov sp, 0FFFEh

        ; video: 640x240 1 bpp, page 1, Microwire idle
        mov dx, 0F983h
        mov al, 0F7h
        out dx, al
        ; palette: pixel 0 -> F900, pixel 1 -> F906 (IBGR nibbles: 4 = dark blue, F = white)
        mov dx, 0F900h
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

        call cls
        mov si, banner
        call puts
        call timer_init

; ---- keyboard echo loop ----
kbloop:
        mov dx, 0F981h
        in al, dx
        test al, 80h
        jz kbloop
        mov dx, 0F920h
        in al, dx
        not al
        out dx, al              ; acknowledge (clears PA7)
        test al, 80h
        jnz kbloop              ; ignore key releases
        cmp al, 67h
        jae kbloop              ; 7F repeat tick and anything odd
        mov bx, keymap
        xlatb
        or al, al
        jz kbloop
        cmp al, 0Dh
        je .enter
        cmp al, 08h
        je .bs
        call putc
        jmp kbloop
.enter:
        call newline
        mov si, prompt
        call puts
        jmp kbloop
.bs:
        cmp byte [col], 2       ; keep the prompt
        jbe kbloop
        dec byte [col]
        mov al, ' '
        call drawc
        jmp kbloop

; ---- 80186 timer 0 at 100 Hz (interrupt type 8) ----
; Timers count at CPU/4 = 1.7898 MHz on the ICON (7.16 MHz 80186).
TICK_COUNT equ 17898

timer_init:
        push es
        xor ax, ax
        mov es, ax
        mov word [es:8*4], tick
        mov [es:8*4+2], cs
        pop es
        mov dx, 0FF56h          ; T0CON: stop
        xor ax, ax
        out dx, ax
        mov dx, 0FF50h          ; T0CNT
        out dx, ax
        mov dx, 0FF52h          ; T0CMPA
        mov ax, TICK_COUNT
        out dx, ax
        mov dx, 0FF56h          ; EN | /INH | INT | CONT
        mov ax, 0E001h
        out dx, ax
        mov dx, 0FF32h          ; TCUCON: unmask, priority 0
        xor ax, ax
        out dx, ax
        mov dx, 0FF28h          ; IMASK: clear the timer bit
        in ax, dx
        and ax, 0FFFEh
        out dx, ax
        sti
        ret

tick:
        push ax
        push dx
        push ds
        push cs
        pop ds
        inc byte [ticks]
        cmp byte [ticks], 100
        jb .eoi
        mov byte [ticks], 0
        inc word [uptime]
        call show_uptime
.eoi:
        mov dx, 0FF22h          ; EOI for interrupt type 8
        mov ax, 8
        out dx, ax
        pop ds
        pop dx
        pop ax
        iret

; draw "up NNNNN s" in the top-right corner without moving the cursor
show_uptime:
        push ax
        push bx
        push cx
        push dx
        push word [row]         ; row and col together
        mov byte [row], 0
        mov byte [col], 79
        mov al, 's'
        call drawc
        mov byte [col], 77
        mov ax, [uptime]
        mov bx, 10
        mov cx, 5
.dig:   xor dx, dx
        div bx
        push ax
        mov al, dl
        add al, '0'
        call drawc
        pop ax
        dec byte [col]
        loop .dig
        mov byte [col], 70
        mov al, 'u'
        call drawc
        inc byte [col]
        mov al, 'p'
        call drawc
        pop word [row]
        pop dx
        pop cx
        pop bx
        pop ax
        ret

; ---- console ----
; cls: clear all three possible page-1 frame buffers, home the cursor
cls:
        mov bx, 3ABAh
.pg:    mov es, bx
        xor di, di
        xor ax, ax
        mov cx, 19200/2
        rep stosw
        add bx, 2000h
        cmp bx, 9ABAh
        jb .pg
        mov byte [row], 0
        mov byte [col], 0
        ret

; puts: DS:SI zero-terminated, 0Ah = new line
puts:
        lodsb
        or al, al
        jz .done
        cmp al, 0Ah
        jne .ch
        call newline
        jmp puts
.ch:    call putc
        jmp puts
.done:  ret

; putc: draw AL at the cursor and advance
putc:
        call drawc
        inc byte [col]
        cmp byte [col], 80
        jb .ok
        call newline
.ok:    ret

newline:
        mov byte [col], 0
        inc byte [row]
        cmp byte [row], 24
        jb .ok
        mov byte [row], 23
        call scroll
.ok:    ret

; scroll every page up one text row (10 scan lines = 800 bytes)
scroll:
        push ds
        mov bx, 3ABAh
.pg:    mov es, bx
        mov ds, bx
        mov si, 800
        xor di, di
        mov cx, (19200-800)/2
        rep movsw
        xor ax, ax
        mov cx, 800/2
        rep stosw
        add bx, 2000h
        cmp bx, 9ABAh
        jb .pg
        pop ds
        ret

; drawc: draw character AL at (row, col) on every page, no cursor move
drawc:
        push ax
        push bx
        push cx
        push si
        push di
        push es
        sub al, 20h
        jb .blank
        cmp al, 5Fh
        jb .glyph
.blank: xor al, al              ; space
.glyph:
        xor ah, ah
        mov si, ax
        shl si, 1
        mov cx, si
        shl si, 2
        add si, cx              ; si = 10 * index
        add si, 3019h           ; ROM font (Rel 2.11 file 0x3019), bottom line first
        ; di = offset of the cell's bottom scan line = (row*10 + 9) * 80 + col
        mov al, [row]
        mov ah, 10
        mul ah
        add ax, 9
        mov cx, 80
        mul cx
        mov cl, [col]
        xor ch, ch
        add ax, cx
        mov di, ax
        mov bx, 3ABAh
.pg:    mov es, bx
        push si
        push di
        mov cx, 10
.line:  push ds
        mov ax, 0F800h
        mov ds, ax
        mov al, [si]
        pop ds
        mov [es:di], al
        inc si
        sub di, 80
        loop .line
        pop di
        pop si
        add bx, 2000h
        cmp bx, 9ABAh
        jb .pg
        pop es
        pop di
        pop si
        pop cx
        pop bx
        pop ax
        ret

; ---- data ----
row     db 0                    ; row and col must stay adjacent (pushed as a word)
col     db 0
ticks   db 0
uptime  dw 0

banner  db 'Hello, ICON!', 0Ah
        db 'Bare-metal 80186 code, loaded by the Rel 2.11 boot ROM from the hard disk.', 0Ah
        db 'No QNX here: this program drives the screen and keyboard itself.', 0Ah
        db 'Type something:', 0Ah
prompt  db '> ', 0

; ICON key number (1..66h) -> ASCII, QNX-mode unshifted column. 0 = ignore.
keymap:
        db 0                                    ; 00
        db 1Bh,'1','2','3','4','5','6','7'      ; 01-08
        db '8','9','0','-','=','`',08h,0        ; 09-10 (0F backspace, 10 reset)
        db 09h,'q','w','e','r','t','y','u'      ; 11-18
        db 'i','o','p',0,0,0,'[',']'            ; 19-20
        db 0,'a','s','d','f','g','h','j'        ; 21-28
        db 'k','l',';',27h,0Dh,0,0,0            ; 29-30
        db 'z','x','c','v','b','n','m',','      ; 31-38
        db '.','/',0,0,0,0,0,' '                ; 39-40
        db 0,08h,'\',0,0,0,0,0                  ; 41-48 (42 rubout)
        db 0,0,0,0,0,0,0,0                      ; 49-50
        db 0,0,0,0,0,'+','7','8'                ; 51-58
        db '9','-','4','5','6',',','1','2'      ; 59-60
        db '3',0Dh,'0','0','.',0Dh              ; 61-66

