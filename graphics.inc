; ===================================================================
;  GRAPHICS.INC  -  VGA Mode 13h (320 x 200, 256 colours)
;
;  Everything of one frame is drawn into an OFF-SCREEN FRAME BUFFER
;  (a second 64000-byte memory block, segment fb_seg).  At the end of the
;  frame the whole buffer is copied to video memory (A000h) with one
;  REP MOVSD, so the picture never flickers.
;  Text is drawn with the 8x8 BIOS ROM font, pixel by pixel, into the
;  same buffer (so the HUD does not flicker either).
; ===================================================================

SCREEN_SEG      equ 0A000h

; ---- colours: 0-15 standard VGA, 32-41 are our own (set_palette) ----
C_BLACK         equ 0
C_BLUE          equ 1
C_RED           equ 4
C_BROWN         equ 6
C_GRAY          equ 8
C_LGREEN        equ 10
C_LRED          equ 12
C_YELLOW        equ 14
C_WHITE         equ 15
C_SKY           equ 32
C_BRICK         equ 33
C_BRICK_DK      equ 34
C_PIPE          equ 35
C_PIPE_LT       equ 36
C_SKIN          equ 37
C_GRASS         equ 38
C_SOIL          equ 39
C_STAIR         equ 40
C_GOLD          equ 41

; ---------------- small macros to keep the drawing code short ----------------
; RECT x,y,w,h,colour   filled rectangle (x,y may be numbers or [memory])
%macro RECT 5
    mov ax,%1
    mov [rect_x],ax
    mov ax,%2
    mov [rect_y],ax
    mov word [rect_w],%3
    mov word [rect_h],%4
    mov byte [rect_c],%5
    call fill_rect
%endmacro

; SPR dx,dy,w,h,colour  rectangle relative to the sprite corner (spr_x,spr_y)
%macro SPR 5
    mov ax,[spr_x]
    add ax,%1
    mov [rect_x],ax
    mov ax,[spr_y]
    add ax,%2
    mov [rect_y],ax
    mov word [rect_w],%3
    mov word [rect_h],%4
    mov byte [rect_c],%5
    call fill_rect
%endmacro

; PANEL x,y,w,h         black message box with a white border
%macro PANEL 4
    RECT %1,%2,%3,%4,C_WHITE
    RECT %1+2,%2+2,%3-4,%4-4,C_BLACK
%endmacro

; TEXT x,y,colour,label  zero-terminated text at pixel position
%macro TEXT 4
    mov dx,%1
    mov bx,%2
    mov cl,%3
    mov si,%4
    call draw_text
%endmacro

; ===================================================================
;  Video mode, palette, memory
; ===================================================================
set_video:
    mov ax,0013h                ; BIOS: VGA 320x200x256
    int 10h
    call set_palette
    ret

text_mode:
    mov ax,0003h
    int 10h
    ret

; Load our own colours (numbers 32..41) into the VGA DAC (values 0..63).
set_palette:
    push ax
    push cx
    push dx
    push si
    mov si,palette
    mov dx,3C8h                 ; DAC write index
    mov al,32
    out dx,al
    inc dx                      ; 3C9h = DAC data
    mov cx,30                   ; 10 colours x 3 bytes
.next:
    lodsb
    out dx,al
    dec cx
    jnz .next
    pop si
    pop dx
    pop cx
    pop ax
    ret

palette:
    db 24,40,63                 ; 32 sky blue
    db 50,24,10                 ; 33 brick
    db 28,10,4                  ; 34 dark brick / mortar
    db 4,42,10                  ; 35 pipe green
    db 30,63,30                 ; 36 pipe highlight
    db 63,50,38                 ; 37 skin
    db 14,50,10                 ; 38 grass
    db 42,26,10                 ; 39 soil
    db 55,38,14                 ; 40 stair block
    db 63,48,0                  ; 41 gold (question block)

; init_memory : give back unused DOS memory, then allocate the frame
;               buffer (64000 bytes = 0FA0h paragraphs).  Also reads the
;               address of the 8x8 ROM font from the BIOS.
init_memory:
    mov bx,1000h                ; keep 64 KB for the program and its stack
    mov ah,4Ah
    int 21h
    mov bx,0FA0h
    mov ah,48h
    int 21h
    jc .fail
    mov [fb_seg],ax
    mov [draw_seg],ax
    push es
    push bp
    mov ax,1130h                ; BIOS: get font pointer
    mov bh,3                    ; 8x8 ROM font
    int 10h
    mov [font_off],bp
    mov [font_seg],es
    pop bp
    pop es
    ret
.fail:
    mov dx,msg_memory
    mov ah,09h
    int 21h
    mov ax,4C01h
    int 21h

; ===================================================================
;  Frame buffer operations
; ===================================================================
; clear_fb : fill the frame buffer with sky colour (REP STOSD), then the
;            unused bottom 8 rows black.
clear_fb:
    push eax
    push ecx
    push edi
    push es
    mov es,[fb_seg]
    xor di,di
    mov eax,C_SKY*01010101h
    mov cx,16000
    cld
    rep stosd
    pop es
    pop edi
    pop ecx
    pop eax
    RECT 0,192,320,8,C_BLACK
    ret

; clear_black : whole buffer black (for the full-screen messages)
clear_black:
    push eax
    push ecx
    push edi
    push es
    mov es,[fb_seg]
    xor di,di
    xor eax,eax
    mov cx,16000
    cld
    rep stosd
    pop es
    pop edi
    pop ecx
    pop eax
    ret

; copy_fb : frame buffer -> video memory (REP MOVSD, 16000 doublewords)
copy_fb:
    push ecx
    push esi
    push edi
    push ds
    push es
    mov ax,SCREEN_SEG
    mov es,ax
    mov ds,[fb_seg]
    xor si,si
    xor di,di
    mov cx,16000
    cld
    rep movsd
    pop es
    pop ds
    pop edi
    pop esi
    pop ecx
    ret

; ---------------------------------------------------------------
; fill_rect : filled rectangle into [draw_seg], fully CLIPPED to the
;             screen on all four sides (so sprites can be half outside).
; Inputs : rect_x, rect_y, rect_w, rect_h (signed words), rect_c
; Registers changed: none
; ---------------------------------------------------------------
fill_rect:
    pusha
    push es
    mov es,[draw_seg]
    mov ax,[rect_x]
    mov bx,[rect_w]
    cmp ax,0
    jge .x1
    add bx,ax                   ; cut the part left of the screen
    xor ax,ax
.x1:
    mov cx,320
    sub cx,ax                   ; room to the right edge
    cmp bx,cx
    jle .x2
    mov bx,cx
.x2:
    cmp bx,0
    jle .done
    mov si,ax                   ; si = first column
    mov ax,[rect_y]
    mov dx,[rect_h]
    cmp ax,0
    jge .y1
    add dx,ax
    xor ax,ax
.y1:
    mov cx,200
    sub cx,ax
    cmp dx,cx
    jle .y2
    mov dx,cx
.y2:
    cmp dx,0
    jle .done
    mov bp,dx                   ; bp = rows to draw
    mov cx,320
    mul cx                      ; ax = y * 320
    add ax,si
    mov di,ax
    mov al,[rect_c]
    cld
.row:
    mov cx,bx
    rep stosb
    add di,320
    sub di,bx
    dec bp
    jnz .row
.done:
    pop es
    popa
    ret

; ===================================================================
;  Text: 8x8 ROM font drawn pixel by pixel into [draw_seg]
; ===================================================================
; draw_char : AL = character, DX = x, BX = y, CL = colour
; Registers changed: none
draw_char:
    pusha
    push ds
    push es
    mov [dc_col],cl
    xor ah,ah
    shl ax,3                    ; 8 bytes per character
    add ax,[font_off]
    mov si,ax
    push dx                     ; MUL destroys DX, so keep the x position
    mov ax,bx
    mov cx,320
    mul cx                      ; ax = y * 320
    pop dx
    add ax,dx                   ; + x
    mov di,ax
    mov bl,[dc_col]
    mov es,[draw_seg]
    mov ds,[font_seg]           ; from here on DS = ROM font segment
    mov cx,8
.row:
    mov al,[si]                 ; one row of the glyph
    inc si
    mov ah,80h
.bit:
    test al,ah
    jz .skip
    mov [es:di],bl
.skip:
    inc di
    shr ah,1
    jnz .bit
    add di,312                  ; next row (320 - 8)
    loop .row
    pop es
    pop ds
    popa
    ret

; draw_text : SI = zero-terminated string, DX = x, BX = y, CL = colour
; Registers changed: none
draw_text:
    push ax
    push dx
    push si
.next:
    mov al,[si]
    inc si
    test al,al
    jz .done
    call draw_char
    add dx,8
    jmp .next
.done:
    pop si
    pop dx
    pop ax
    ret

; draw_num : EAX = value, CH = number of digits (zero padded),
;            CL = colour, DX = x, BX = y.
;   The value is divided by 10 again and again; each remainder is pushed
;   on the stack and popped back so the digits come out left to right.
; Registers changed: none
draw_num:
    pushad
    mov [dn_col],cl
    mov [dn_x],dx
    mov [dn_y],bx
    movzx ecx,ch
    mov [dn_n],cx
    mov ebx,10
.div:
    xor edx,edx
    div ebx
    push dx
    dec cx
    jnz .div
    mov cx,[dn_n]
.show:
    pop ax
    add al,'0'
    mov dx,[dn_x]
    mov bx,[dn_y]
    push cx
    mov cl,[dn_col]
    call draw_char
    pop cx
    add word [dn_x],8
    dec cx
    jnz .show
    popad
    ret

; ===================================================================
;  Tiles.  draw_tile : AL = tile code, (spr_x,spr_y) = top-left pixel,
;  [dm_row] = map row (the ground shows grass only on row 10).
; ===================================================================
tile_jump:
    dw t_none,t_ground,t_brick,t_q,t_q,t_empty
    dw t_pipe_tl,t_pipe_tr,t_pipe_bl,t_pipe_br
    dw t_stair,t_coin,t_flag

draw_tile:
    push bx
    mov bl,al
    xor bh,bh
    shl bx,1
    mov bx,[tile_jump+bx]
    call bx
    pop bx
    ret

t_none:
    ret
t_ground:
    SPR 0,0,16,16,C_SOIL
    cmp word [dm_row],10
    jne .dots
    SPR 0,0,16,4,C_GRASS
.dots:
    SPR 4,8,2,2,C_BRICK_DK
    SPR 11,12,2,2,C_BRICK_DK
    ret
t_brick:
    SPR 0,0,16,16,C_BRICK
    SPR 0,5,16,1,C_BRICK_DK
    SPR 0,10,16,1,C_BRICK_DK
    SPR 0,15,16,1,C_BRICK_DK
    SPR 7,0,1,5,C_BRICK_DK
    SPR 3,6,1,4,C_BRICK_DK
    SPR 11,6,1,4,C_BRICK_DK
    SPR 7,11,1,4,C_BRICK_DK
    ret
t_q:                            ; "?" block (coin or mushroom look the same)
    SPR 0,0,16,16,C_BRICK_DK
    SPR 1,1,14,14,C_GOLD
    push dx
    push bx
    push cx
    push ax
    mov dx,[spr_x]
    add dx,4
    mov bx,[spr_y]
    add bx,4
    mov cl,C_BRICK_DK
    mov al,'?'
    call draw_char
    pop ax
    pop cx
    pop bx
    pop dx
    ret
t_empty:
    SPR 0,0,16,16,C_BRICK_DK
    SPR 1,1,14,14,C_BROWN
    ret
t_pipe_tl:
    SPR 0,0,16,16,C_PIPE
    SPR 4,0,3,16,C_PIPE_LT
    SPR 0,0,16,1,C_BLACK
    SPR 0,0,1,16,C_BLACK
    ret
t_pipe_tr:
    SPR 0,0,16,16,C_PIPE
    SPR 9,0,3,16,C_PIPE_LT
    SPR 0,0,16,1,C_BLACK
    SPR 15,0,1,16,C_BLACK
    ret
t_pipe_bl:
    SPR 0,0,16,16,C_PIPE
    SPR 4,0,3,16,C_PIPE_LT
    SPR 0,0,1,16,C_BLACK
    ret
t_pipe_br:
    SPR 0,0,16,16,C_PIPE
    SPR 9,0,3,16,C_PIPE_LT
    SPR 15,0,1,16,C_BLACK
    ret
t_stair:
    SPR 0,0,16,16,C_STAIR
    SPR 0,15,16,1,C_BRICK_DK
    SPR 15,0,1,16,C_BRICK_DK
    SPR 0,0,16,1,C_YELLOW
    ret
t_coin:
    SPR 6,1,4,14,C_YELLOW
    SPR 4,3,8,10,C_YELLOW
    SPR 7,4,2,8,C_BROWN
    ret
t_flag:
    SPR 7,0,3,16,C_WHITE
    cmp word [dm_row],2
    jne .done
    SPR 5,0,7,5,C_YELLOW        ; ball on top of the pole
    SPR 10,6,6,5,C_RED          ; flag cloth
.done:
    ret

; ---------------------------------------------------------------
; draw_map : the visible part of the working map (manual 5.3).
;   first column = cam_x / 16, first column starts at x = -(cam_x mod 16);
;   21 columns are drawn so one partial column scrolls pixel by pixel.
;   Row 0 is the HUD and is not drawn here.
; ---------------------------------------------------------------
draw_map:
    pusha
    mov ax,[cam_x]
    shr ax,4
    mov [dm_col],ax
    mov ax,[cam_x]
    and ax,15
    neg ax
    mov [dm_sx0],ax
    mov word [dm_row],1
.rowloop:
    mov word [dm_i],0
.colloop:
    mov bx,[dm_col]
    add bx,[dm_i]
    cmp bx,LEVEL_W
    jae .next
    mov ax,[dm_row]
    mov cx,LEVEL_W
    mul cx
    add ax,bx
    mov si,ax
    mov al,[map+si]             ; based-indexed access to the working map
    test al,al
    jz .next
    mov bx,[dm_i]
    shl bx,4
    add bx,[dm_sx0]
    mov [spr_x],bx
    mov bx,[dm_row]
    shl bx,4
    mov [spr_y],bx
    call draw_tile
.next:
    inc word [dm_i]
    cmp word [dm_i],21
    jb .colloop
    inc word [dm_row]
    cmp word [dm_row],LEVEL_H
    jb .rowloop
    popa
    ret

; draw_clouds : four clouds that scroll at HALF the camera speed (bonus)
draw_clouds:
    pusha
    mov si,cloud_tbl
    mov cx,4
.next:
    mov ax,[si]
    mov dx,[cam_x]
    shr dx,1
    sub ax,dx
    mov [spr_x],ax
    mov ax,[si+2]
    mov [spr_y],ax
    SPR 0,6,34,8,C_WHITE
    SPR 7,0,18,14,C_WHITE
    add si,4
    dec cx                      ; (not LOOP: its range is only 127 bytes)
    jnz .next
    popa
    ret

cloud_tbl:
    dw 40,30, 230,48, 420,28, 600,44

; ===================================================================
;  Sprites  (drawn at spr_x, spr_y = top-left on the SCREEN)
; ===================================================================
; draw_mario_small : 16 x 16, eye shows the facing direction
draw_mario_small:
    SPR 3,0,10,3,C_RED          ; hat
    SPR 2,3,12,2,C_RED          ; brim
    SPR 3,5,10,4,C_SKIN         ; face
    SPR 3,8,10,1,C_BROWN        ; moustache
    SPR 2,9,12,3,C_RED          ; shirt
    SPR 3,12,10,2,C_BLUE        ; overalls
    test byte [frame_cnt],4     ; feet alternate while running
    jnz .legs2
    SPR 2,14,5,2,C_BROWN
    SPR 9,14,5,2,C_BROWN
    jmp .eye
.legs2:
    SPR 1,14,5,2,C_BROWN
    SPR 10,14,5,2,C_BROWN
.eye:
    cmp byte [facing],0
    je .left
    SPR 9,6,1,2,C_BLACK
    ret
.left:
    SPR 6,6,1,2,C_BLACK
    ret

; draw_mario_super : 16 x 32
draw_mario_super:
    SPR 3,0,10,4,C_RED
    SPR 2,4,12,3,C_RED
    SPR 3,7,10,7,C_SKIN
    SPR 3,12,10,2,C_BROWN
    SPR 2,14,12,7,C_RED
    SPR 3,21,10,7,C_BLUE
    test byte [frame_cnt],4
    jnz .legs2
    SPR 2,28,5,4,C_BROWN
    SPR 9,28,5,4,C_BROWN
    jmp .eye
.legs2:
    SPR 1,28,5,4,C_BROWN
    SPR 10,28,5,4,C_BROWN
.eye:
    cmp byte [facing],0
    je .left
    SPR 9,9,1,3,C_BLACK
    ret
.left:
    SPR 6,9,1,3,C_BLACK
    ret

; draw_goomba : 16 x 16
draw_goomba:
    SPR 2,0,12,8,C_BROWN
    SPR 0,5,16,6,C_BROWN
    SPR 2,12,5,4,C_BLACK
    SPR 9,12,5,4,C_BLACK
    SPR 3,3,3,4,C_WHITE
    SPR 10,3,3,4,C_WHITE
    SPR 4,5,1,2,C_BLACK
    SPR 11,5,1,2,C_BLACK
    ret
draw_goomba_flat:
    SPR 0,11,16,5,C_BROWN
    SPR 2,14,4,2,C_BLACK
    SPR 10,14,4,2,C_BLACK
    ret

; draw_mushroom_spr : 16 x 16 red power-up mushroom
draw_mushroom_spr:
    SPR 3,0,10,3,C_RED
    SPR 0,3,16,6,C_RED
    SPR 2,2,4,3,C_WHITE
    SPR 10,2,4,3,C_WHITE
    SPR 4,9,8,7,C_SKIN
    SPR 5,11,2,2,C_BLACK
    SPR 9,11,2,2,C_BLACK
    ret

draw_coin_spr:
    SPR 6,0,4,16,C_YELLOW
    SPR 4,2,8,12,C_YELLOW
    SPR 7,3,2,10,C_BROWN
    ret

; ---------------------------------------------------------------
; draw_player : Mario (small or super) at world position - camera.
; While invulnerable he is drawn only on alternate frames (blinking).
; ---------------------------------------------------------------
draw_player:
    test byte [invuln],2
    jnz .done
    mov ax,[player_x]
    sub ax,[cam_x]
    mov [spr_x],ax
    mov ax,[player_y]
    mov [spr_y],ax
    cmp byte [health],2
    je .super
    call draw_mario_small
    ret
.super:
    call draw_mario_super
.done:
    ret

draw_mushroom:
    cmp byte [m_active],1
    jne .done
    mov ax,[m_x]
    sub ax,[cam_x]
    mov [spr_x],ax
    mov ax,[m_y]
    mov [spr_y],ax
    call draw_mushroom_spr
.done:
    ret

; draw_pop : the coin that jumps out of a "?" block (a few frames)
draw_pop:
    cmp byte [pop_t],0
    je .done
    mov ax,[pop_x]
    sub ax,[cam_x]
    mov [spr_x],ax
    movzx ax,byte [pop_t]
    shl ax,1
    neg ax
    add ax,[pop_y]              ; coin rises while the timer runs out
    sub ax,16
    mov [spr_y],ax
    call draw_coin_spr
    dec byte [pop_t]
.done:
    ret

draw_enemies:
    pusha
    mov si,enemy_tbl
    mov cx,NUM_ENEMIES
.next:
    mov al,[si+E_ST]
    cmp al,1
    je .walk
    cmp al,2
    je .flat
    jmp .skip
.walk:
    mov ax,[si+E_X]
    sub ax,[cam_x]
    mov [spr_x],ax
    mov ax,[si+E_Y]
    mov [spr_y],ax
    call draw_goomba
    jmp .skip
.flat:
    mov ax,[si+E_X]
    sub ax,[cam_x]
    mov [spr_x],ax
    mov ax,[si+E_Y]
    mov [spr_y],ax
    call draw_goomba_flat
.skip:
    add si,E_SIZE
    dec cx
    jnz .next
    popa
    ret

; A small heart (9 x 8 pixels) at (spr_x, spr_y)
%macro HEART 1
    SPR 1,0,3,2,%1
    SPR 5,0,3,2,%1
    SPR 0,2,9,3,%1
    SPR 1,5,7,1,%1
    SPR 3,6,3,1,%1
%endmacro
heart_full:
    HEART C_LRED
    ret
heart_empty:
    HEART C_GRAY
    ret

; ---------------------------------------------------------------
; draw_hud : top 16-pixel strip (manual 5.14), updated every frame:
;     SCORE   COINS  WORLD  TIME  LIVES  HEALTH
; Registers changed: none
; ---------------------------------------------------------------
draw_hud:
    pusha
    RECT 0,0,320,16,C_BLACK
    TEXT 8,0,C_YELLOW,s_h_score
    TEXT 72,0,C_YELLOW,s_h_coins
    TEXT 128,0,C_YELLOW,s_h_world
    TEXT 184,0,C_YELLOW,s_h_time
    TEXT 232,0,C_YELLOW,s_h_lives
    TEXT 272,0,C_YELLOW,s_h_health
    mov eax,[score]
    mov ch,6
    mov cl,C_WHITE
    mov dx,8
    mov bx,8
    call draw_num
    TEXT 72,8,C_WHITE,s_x
    movzx eax,byte [coins]
    mov ch,2
    mov cl,C_WHITE
    mov dx,80
    mov bx,8
    call draw_num
    TEXT 128,8,C_WHITE,s_world_val
    movzx eax,word [time_left]
    mov ch,3
    mov cl,C_WHITE
    mov dx,184
    mov bx,8
    call draw_num
    TEXT 232,8,C_WHITE,s_x
    movzx eax,byte [lives]
    mov ch,2
    mov cl,C_WHITE
    mov dx,240
    mov bx,8
    call draw_num
    mov word [spr_x],272
    mov word [spr_y],8
    cmp byte [health],1
    jb .e1
    call heart_full
    jmp .h2
.e1:
    call heart_empty
.h2:
    mov word [spr_x],290
    cmp byte [health],2
    jb .e2
    call heart_full
    jmp .done
.e2:
    call heart_empty
.done:
    popa
    ret

; draw_world : everything of the playing screen, into the frame buffer
draw_world:
    call clear_fb
    call draw_clouds
    call draw_map
    call draw_pop
    call draw_mushroom
    call draw_enemies
    call draw_player
    call draw_hud
    ret

; draw_frame : draw_world + copy to video memory (manual 5.13 steps 9-10)
draw_frame:
    call draw_world
    call copy_fb
    ret
