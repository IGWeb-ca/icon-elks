; Test boot sector for ICON BIOS: uses only BIOS calls, like a PC boot sector.
        cpu 186
        org 7C00h
        jmp short start
        nop
start:  xor ax, ax
        mov ds, ax
        mov ss, ax
        mov sp, 7C00h
        mov si, msg
        call puts
        ; read sector 2 of drive A: to 0000:8000 and print its text
        xor ax, ax
        mov es, ax
        mov bx, 8000h
        mov ax, 0201h
        mov cx, 0002h
        xor dx, dx
        int 13h
        jc .rerr
        mov si, 8000h
        call puts
        jmp .keys
.rerr:  mov si, msg_err
        call puts
.keys:  mov si, msg_keys
        call puts
.k:     xor ah, ah
        int 16h
        or al, al
        jz .k
        cmp al, 0Dh
        jne .p
        mov ah, 0Eh
        int 10h
        mov al, 0Ah
.p:     mov ah, 0Eh
        int 10h
        jmp .k
puts:   lodsb
        or al, al
        jz .d
        mov ah, 0Eh
        int 10h
        jmp puts
.d:     ret
msg      db 'Boot sector loaded by INT 19h from drive A: (on the ICON hard disk).', 0Dh, 0Ah, 0
msg_err  db 'INT 13h read failed!', 0Dh, 0Ah, 0
msg_keys db 'Keyboard through INT 16h, screen through INT 10h. Type:', 0Dh, 0Ah, 0
        times 510-($-$$) db 0
        dw 0AA55h
        db 'Sector 2 read back through INT 13h.', 0Dh, 0Ah, 0
        times 1024-($-$$) db 0
