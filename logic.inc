; ===================================================================
;  LOGIC.INC  -  keyboard, timing, physics, tile collision, blocks,
;                mushroom, enemies, scoring
;  All positions are WORLD pixels; the screen position is x - cam_x.
; ===================================================================

; ---- sizes / physics (pixels per frame, about 35 frames per second) ----
PLAYER_W        equ 16
MAX_WALK        equ 3
MAX_RUN         equ 5
JUMP_SPEED      equ -12         ; rises about 66 px = 4 tiles
JUMP_CUT        equ -4          ; Space released while rising: cut the jump
MAX_FALL        equ 8
STOMP_BOUNCE    equ -6
START_X         equ 32
START_Y         equ 144         ; small Mario stands on row 9 (9*16)
LEVEL_PIXELS    equ 960
MAX_CAM         equ 640         ; level width - 320
PIT_Y           equ 192         ; top of Mario below the map = pit death

START_TIME      equ 300
INVULN_FRAMES   equ 70          ; 2 seconds at 35 frames per second
DEATH_HOLD      equ 12
DEATH_HOP       equ -9
LIFE_LOST_TICKS equ 37          ; about 2 seconds of BIOS ticks
TICKS_PER_10S   equ 182
FLAT_FRAMES     equ 35          ; flat Goomba stays about 1 second

; enemy record layout (8 bytes)
E_X             equ 0
E_Y             equ 2
E_ST            equ 4
E_DIR           equ 5
E_T             equ 6
E_SIZE          equ 8

; tile codes
T_SKY           equ 0
T_BRICK         equ 2
T_QCOIN         equ 3
T_QMUSH         equ 4
T_EMPTY         equ 5
T_COIN          equ 11
T_FLAG          equ 12

; game states (manual 5.12)
ST_TITLE        equ 0
ST_PLAYING      equ 1
ST_PAUSED       equ 2
ST_DYING        equ 3
ST_LIFELOST     equ 4
ST_WIN          equ 5
ST_COMPLETE     equ 6
ST_GAMEOVER     equ 7
ST_EXIT         equ 8

; scan codes (Appendix A.3)
SC_ESC          equ 01h
SC_P            equ 19h
SC_A            equ 1Eh
SC_D            equ 20h
SC_ENTER        equ 1Ch
SC_SPACE        equ 39h
SC_UP           equ 48h
SC_DOWN         equ 50h
SC_LEFT         equ 4Bh
SC_RIGHT        equ 4Dh
SC_LSHIFT       equ 2Ah

; ===================================================================
;  KEYBOARD - our own INT 09h handler with a 128-byte key-state table
;  (1 = held), so several keys work together.  last_key = newest key
;  that was just pressed (for P / ESC / ENTER / menu keys).
; ===================================================================
install_keyboard:
    push ax
    push bx
    push dx
    push es
    mov ax,3509h                ; DOS: get vector 09h -> ES:BX
    int 21h
    mov [old_int9],bx
    mov [old_int9+2],es
    mov dx,keyboard_isr
    mov ax,2509h                ; DOS: set vector 09h to our handler
    int 21h
    pop es
    pop dx
    pop bx
    pop ax
    ret

remove_keyboard:
    push ax
    push dx
    push ds
    mov dx,[old_int9]
    mov ax,[old_int9+2]
    mov ds,ax
    mov ax,2509h                ; put the original handler back
    int 21h
    pop ds
    pop dx
    pop ax
    ret

keyboard_isr:
    push ax
    push bx
    push ds
    push cs
    pop ds
    in al,60h                   ; scan code from the keyboard port
    cmp al,0E0h                 ; prefix of grey arrow keys: ignore it
    je .done
    mov ah,al                   ; bit 7 = key released
    and al,7Fh
    xor bh,bh
    mov bl,al
    test ah,80h
    jnz .released
    cmp byte [key_state+bx],0
    jne .done                   ; keyboard auto-repeat: ignore
    mov byte [key_state+bx],1
    mov [last_key],al
    jmp .done
.released:
    mov byte [key_state+bx],0
.done:
    mov al,20h                  ; end of interrupt
    out 20h,al
    pop ds
    pop bx
    pop ax
    iret

; ===================================================================
;  TIMING - one frame = 2 vertical retraces (about 35 frames/second)
; ===================================================================
wait_retrace:
    push ax
    push dx
    mov dx,3DAh
.in_retrace:
    in al,dx
    test al,8
    jnz .in_retrace
.not_yet:
    in al,dx
    test al,8
    jz .not_yet
    pop dx
    pop ax
    ret

wait_frame:
    call wait_retrace
    call wait_retrace
    ret

; read_ticks : AX = low word of the BIOS tick counter (18.2 per second)
read_ticks:
    push ds
    mov ax,0040h
    mov ds,ax
    mov ax,[006Ch]
    pop ds
    ret

sync_clock:
    push ax
    call read_ticks
    mov [last_tick],ax
    pop ax
    ret

; wait_ticks : wait BX BIOS ticks of real time (no delay loop)
wait_ticks:
    push ax
    push cx
    call read_ticks
    mov cx,ax
.again:
    call read_ticks
    sub ax,cx
    cmp ax,bx
    jb .again
    pop cx
    pop ax
    ret

; ---------------------------------------------------------------
; update_clock : 300-second clock, one unit per REAL second.
;   10 seconds = 182 ticks:  acc += 10*ticks; while acc>=182: time--.
; Frozen while dying or after the flag.  Reaching 0 kills Mario.
; ---------------------------------------------------------------
update_clock:
    push ax
    push bx
    push cx
    push dx
    cmp byte [dying],1
    je .done
    cmp byte [flag_hit],1
    je .done
    call read_ticks
    mov bx,ax
    sub ax,[last_tick]
    mov [last_tick],bx
    cmp ax,40
    jbe .small
    mov ax,40
.small:
    mov cx,10
    mul cx
    add [tick_acc],ax
.next_second:
    cmp word [tick_acc],TICKS_PER_10S
    jb .done
    sub word [tick_acc],TICKS_PER_10S
    cmp word [time_left],0
    je .done
    dec word [time_left]
    cmp word [time_left],0
    jne .next_second
    call kill_mario             ; clock reached 0
.done:
    pop dx
    pop cx
    pop bx
    pop ax
    ret

update_invuln:
    cmp byte [invuln],0
    je .done
    dec byte [invuln]
.done:
    ret

; ===================================================================
;  Game / life reset (manual 5.8 table)
; ===================================================================
; reset_game : brand-new game: score 0, coins 0, lives 3, then the level.
reset_game:
    mov dword [score],0
    mov byte [coins],0
    mov byte [lives],3
    call reset_life
    ret

; reset_life : restart the level for one life.  Score, coins and lives
; are kept.  The working map is copied back from the original with ONE
; block-move (REP MOVSB), enemies/mushroom are reset, Mario is Small.
reset_life:
    push ax
    push cx
    push si
    push di
    push es
    push cs
    pop es
    mov si,map_orig
    mov di,map
    mov cx,MAP_SIZE
    cld
    rep movsb                   ; ResetMap
    mov si,enemy_init
    mov di,enemy_tbl
    mov cx,NUM_ENEMIES*8
    rep movsb                   ; enemies back to their start
    pop es
    pop di
    pop si
    pop cx
    pop ax
    mov byte [m_active],0
    mov byte [pop_t],0
    mov byte [health],1
    mov word [ph],16
    mov byte [invuln],0
    mov byte [dying],0
    mov byte [death_pit],0
    mov byte [flag_hit],0
    mov byte [chain],0
    mov word [time_left],START_TIME
    mov word [tick_acc],0
    mov word [cam_x],0
    mov word [player_x],START_X
    mov word [player_y],START_Y
    mov word [player_vx],0
    mov word [player_vy],0
    mov byte [on_ground],1
    mov byte [facing],1
    mov byte [jump_lock],1
    mov word [frame_cnt],0
    call sync_clock
    ret

; ===================================================================
;  Tile access (Module 3).  get_tile : AX = pixel x, BX = pixel y
;  -> AL = tile code.  Outside the map: left/right = solid wall (1),
;  above/below = sky (0).  Registers changed: AX only.
; ===================================================================
get_tile:
    push bx
    push cx
    push dx
    push si
    cmp ax,0
    jl .wall
    cmp ax,LEVEL_PIXELS
    jge .wall
    cmp bx,0
    jl .sky
    cmp bx,192
    jge .sky
    mov cx,ax
    mov ax,bx
    shr ax,4                    ; row
    mov dx,LEVEL_W
    mul dx
    shr cx,4                    ; column
    add ax,cx
    mov si,ax
    mov al,[map+si]
    jmp .out
.wall:
    mov al,1
    jmp .out
.sky:
    xor al,al
.out:
    pop si
    pop dx
    pop cx
    pop bx
    ret

; tile_solid : like get_tile, Carry = solid (codes 1..10)
tile_solid:
    call get_tile
    cmp al,1
    jb .no
    cmp al,10
    ja .no
    stc
    ret
.no:
    clc
    ret

; ---------------------------------------------------------------
; scoring
; ---------------------------------------------------------------
; add_score : AX = points.  32-bit ADD, clamped to 999,999.
add_score:
    push eax
    movzx eax,ax
    add [score],eax
    cmp dword [score],999999
    jbe .ok
    mov dword [score],999999
.ok:
    pop eax
    ret

; add_life : lives + 1, never above 99
add_life:
    cmp byte [lives],99
    jae .done
    inc byte [lives]
.done:
    ret

; add_coin : coins + 1, +200 points; 100 coins = extra life, coins -> 0
add_coin:
    push ax
    inc byte [coins]
    mov ax,200
    call add_score
    cmp byte [coins],100
    jb .done
    mov byte [coins],0
    call add_life
.done:
    pop ax
    ret

; ===================================================================
;  Mario: movement, gravity, tile collision (one axis at a time)
; ===================================================================
update_ph:                      ; hitbox height: Small 16, Super 32
    mov word [ph],16
    cmp byte [health],2
    jne .done
    mov word [ph],32
.done:
    ret

update_player:
    call update_ph
    ; ---- 1. wanted direction and speed limit ----
    xor cx,cx
    cmp byte [key_state+SC_LEFT],0
    jne .go_left
    cmp byte [key_state+SC_A],0
    je .test_right
.go_left:
    dec cx
.test_right:
    cmp byte [key_state+SC_RIGHT],0
    jne .go_right
    cmp byte [key_state+SC_D],0
    je .dir_done
.go_right:
    inc cx
.dir_done:
    mov dx,MAX_WALK
    cmp byte [key_state+SC_LSHIFT],0
    je .speed_set
    mov dx,MAX_RUN              ; Left Shift = run
.speed_set:
    mov ax,[player_vx]
    cmp cx,0
    je .friction
    add ax,cx
    cmp ax,dx
    jle .c1
    mov ax,dx
.c1:
    neg dx
    cmp ax,dx
    jge .c2
    mov ax,dx
.c2:
    mov byte [facing],1
    cmp cx,0
    jg .store_vx
    mov byte [facing],0
    jmp .store_vx
.friction:
    cmp ax,0
    je .store_vx
    jl .fr_neg
    dec ax
    jmp .store_vx
.fr_neg:
    inc ax
.store_vx:
    mov [player_vx],ax

    ; ---- 2. horizontal move: left wall = camera, right end of level ----
    mov ax,[player_x]
    add ax,[player_vx]
    cmp ax,[cam_x]
    jge .l_ok
    mov ax,[cam_x]              ; cannot walk left of the screen
    mov word [player_vx],0
.l_ok:
    cmp ax,LEVEL_PIXELS-PLAYER_W
    jle .r_ok
    mov ax,LEVEL_PIXELS-PLAYER_W
    mov word [player_vx],0
.r_ok:
    mov [new_x],ax
    cmp word [player_vx],0
    je .x_store
    mov cx,ax
    cmp word [player_vx],0
    jl .edge
    add cx,PLAYER_W-1           ; moving right: test the right edge
.edge:
    mov [probe_x],cx
    mov ax,[probe_x]
    mov bx,[player_y]
    call tile_solid
    jc .blocked
    mov ax,[probe_x]
    mov bx,[player_y]
    add bx,15
    call tile_solid
    jc .blocked
    mov ax,[probe_x]
    mov bx,[player_y]
    add bx,[ph]
    dec bx
    call tile_solid
    jc .blocked
    jmp .x_store
.blocked:
    mov ax,[probe_x]
    shr ax,4
    shl ax,4                    ; left edge of the tile that blocks him
    cmp word [player_vx],0
    jl .snap_left
    sub ax,PLAYER_W             ; stand against the wall on its left
    jmp .snapped
.snap_left:
    add ax,16                   ; stand against the wall on its right
.snapped:
    mov [new_x],ax
    mov word [player_vx],0
.x_store:
    mov ax,[new_x]
    mov [player_x],ax

    ; ---- 3. jump: only from the ground, Space must be released again ----
    cmp byte [key_state+SC_SPACE],0
    jne .jump_key
    cmp byte [key_state+SC_UP],0
    jne .jump_key
    mov byte [jump_lock],0
    cmp word [player_vy],JUMP_CUT       ; variable jump height
    jge .gravity
    mov word [player_vy],JUMP_CUT
    jmp .gravity
.jump_key:
    cmp byte [on_ground],1
    jne .gravity
    cmp byte [jump_lock],0
    jne .gravity
    mov word [player_vy],JUMP_SPEED
    mov byte [on_ground],0
    mov byte [jump_lock],1

    ; ---- 4. gravity ----
.gravity:
    mov ax,[player_vy]
    cmp ax,MAX_FALL
    jge .vertical
    inc ax
.vertical:
    mov [player_vy],ax

    ; ---- 5. vertical move ----
    mov ax,[player_y]
    add ax,[player_vy]
    mov [new_y],ax
    mov byte [on_ground],0
    cmp word [player_vy],0
    jl .up
    ; falling: test the tile under both feet
    mov bx,[new_y]
    add bx,[ph]
    dec bx
    mov [probe_y],bx
    mov ax,[player_x]
    add ax,2
    mov bx,[probe_y]
    call tile_solid
    jc .land
    mov ax,[player_x]
    add ax,13
    mov bx,[probe_y]
    call tile_solid
    jc .land
    jmp .v_store
.land:
    mov ax,[probe_y]
    shr ax,4
    shl ax,4
    sub ax,[ph]                 ; feet on top of the tile
    mov [new_y],ax
    mov word [player_vy],0
    mov byte [on_ground],1
    mov byte [chain],0          ; landing resets the stomp chain
    jmp .v_store
.up:
    ; rising: test the tile above the head
    mov ax,[player_x]
    add ax,3
    mov bx,[new_y]
    call tile_solid
    jc .bump
    mov ax,[player_x]
    add ax,12
    mov bx,[new_y]
    call tile_solid
    jc .bump
    jmp .v_store
.bump:
    mov ax,[new_y]
    shr ax,4
    mov [hit_row],ax            ; the row of the block that was hit
    inc ax
    shl ax,4
    mov [new_y],ax              ; head just below the block
    mov word [player_vy],0
    mov ax,[player_x]
    add ax,8
    shr ax,4                    ; tile under the horizontal centre of the head
    mov bx,[hit_row]
    call trigger_block
.v_store:
    mov ax,[new_y]
    mov [player_y],ax
    cmp ax,PIT_Y                ; top of Mario below the map: pit!
    jl .done
    cmp byte [dying],1
    je .done
    mov byte [death_pit],1
    call kill_mario
.done:
    ret

; ---------------------------------------------------------------
; trigger_block : Mario's head hit tile (AX = column, BX = row) from below
;   brick   : Small = nothing; Super = destroyed, +50
;   "?" coin: becomes empty block, coin pops out (+200, coins+1)
;   "?" mush: becomes empty block, a mushroom appears on top
; Changes the WORKING map only.  Registers changed: none.
; ---------------------------------------------------------------
trigger_block:
    pusha
    mov [tb_col],ax
    mov [tb_row],bx
    mov ax,bx
    mov cx,LEVEL_W
    mul cx
    add ax,[tb_col]
    mov si,ax
    mov al,[map+si]
    cmp al,T_BRICK
    je .brick
    cmp al,T_QCOIN
    je .qcoin
    cmp al,T_QMUSH
    je .qmush
    jmp .done
.brick:
    cmp byte [health],2
    jb .done                    ; Small Mario only bumps it
    mov byte [map+si],T_SKY
    mov ax,50
    call add_score
    jmp .done
.qcoin:
    mov byte [map+si],T_EMPTY
    call add_coin
    mov ax,[tb_col]
    shl ax,4
    mov [pop_x],ax
    mov ax,[tb_row]
    shl ax,4
    mov [pop_y],ax
    mov byte [pop_t],10
    jmp .done
.qmush:
    mov byte [map+si],T_EMPTY
    mov ax,[tb_col]
    shl ax,4
    mov [m_x],ax
    mov ax,[tb_row]
    shl ax,4
    sub ax,16                   ; on top of its block
    mov [m_y],ax
    mov word [m_dir],1          ; moves right, 1 pixel per frame
    mov word [m_vy],0
    mov byte [m_active],1
.done:
    popa
    ret

; ===================================================================
;  Coins lying on the map: collect on overlap (+200, tile becomes sky)
; ===================================================================
check_map_coins:
    pusha
    mov bx,[player_y]
    mov [cc_y],bx
    mov bx,[ph]
    mov [cc_h],bx
    ; test the tiles at Mario's left/right edge and at head/middle/feet
    mov word [cc_i],0
.next:
    mov bx,[cc_i]
    cmp bx,6
    jae .done
    ; point list: i even = x+3, odd = x+12 ; i/2 picks y, y+h/2, y+h-1
    mov ax,[player_x]
    add ax,3
    test bx,1
    jz .xset
    add ax,9
.xset:
    shr bx,1
    mov dx,[cc_y]
    cmp bx,0
    je .yset
    add dx,[cc_h]
    dec dx
    cmp bx,1
    jne .yset
    mov dx,[cc_y]
    mov cx,[cc_h]
    shr cx,1
    add dx,cx
.yset:
    mov bx,dx
    mov [cc_px],ax
    mov [cc_py],bx
    call get_tile
    cmp al,T_COIN
    jne .skip
    ; index = row*60+col, make the tile sky and score
    mov ax,[cc_py]
    shr ax,4
    mov cx,LEVEL_W
    mul cx
    mov bx,[cc_px]
    shr bx,4
    add ax,bx
    mov si,ax
    mov byte [map+si],T_SKY
    call add_coin
.skip:
    inc word [cc_i]
    jmp .next
.done:
    popa
    ret

; ===================================================================
;  Mushroom (manual 5.9): moves right 1 px/frame, gravity, turns at
;  walls, disappears in a pit or left of the screen, collected = Super.
; ===================================================================
update_mushroom:
    pusha
    cmp byte [m_active],1
    je .mush_go           ; was "jne .done": target too far for a short jump
    jmp .done
.mush_go:
    ; ---- horizontal ----
    mov ax,[m_x]
    add ax,[m_dir]
    mov [mu_nx],ax
    mov cx,ax
    cmp word [m_dir],0
    jl .edge
    add cx,15
.edge:
    mov ax,cx
    mov bx,[m_y]
    add bx,8
    call tile_solid
    jc .turn
    mov ax,cx
    mov bx,[m_y]
    add bx,14
    call tile_solid
    jc .turn
    mov ax,[mu_nx]
    mov [m_x],ax
    jmp .vert
.turn:
    neg word [m_dir]
.vert:
    mov ax,[m_vy]
    cmp ax,6
    jge .g_ok
    inc ax
.g_ok:
    mov [m_vy],ax
    mov ax,[m_y]
    add ax,[m_vy]
    mov [mu_ny],ax
    mov bx,ax
    add bx,15
    mov [probe_y],bx
    mov ax,[m_x]
    add ax,3
    mov bx,[probe_y]
    call tile_solid
    jc .land
    mov ax,[m_x]
    add ax,12
    mov bx,[probe_y]
    call tile_solid
    jc .land
    mov ax,[mu_ny]
    mov [m_y],ax
    jmp .gone_check
.land:
    mov ax,[probe_y]
    shr ax,4
    shl ax,4
    sub ax,16
    mov [m_y],ax
    mov word [m_vy],0
.gone_check:
    cmp word [m_y],PIT_Y
    jge .remove                 ; fell into a pit
    mov ax,[m_x]
    add ax,32
    cmp ax,[cam_x]
    jl .remove                  ; left behind
    ; ---- collected by Mario? ----
    cmp byte [dying],1
    je .done
    mov ax,[m_x]
    mov [ob_x],ax
    mov ax,[m_y]
    mov [ob_y],ax
    mov word [ob_w],16
    mov word [ob_h],16
    call box_overlap
    jnc .done
    mov byte [m_active],0
    mov ax,1000
    call add_score              ; +1000 even when already Super
    cmp byte [health],2
    je .done
    mov byte [health],2         ; Small -> Super, feet stay fixed
    sub word [player_y],16
    call update_ph
    jmp .done
.remove:
    mov byte [m_active],0
.done:
    popa
    ret

; box_overlap : Mario box (player_x,player_y,16,[ph]) against
;               (ob_x,ob_y,ob_w,ob_h).  Carry = overlap.
box_overlap:
    push ax
    mov ax,[ob_x]
    add ax,[ob_w]
    cmp [player_x],ax
    jge .no
    mov ax,[player_x]
    add ax,PLAYER_W
    cmp ax,[ob_x]
    jle .no
    mov ax,[ob_y]
    add ax,[ob_h]
    cmp [player_y],ax
    jge .no
    mov ax,[player_y]
    add ax,[ph]
    cmp ax,[ob_y]
    jle .no
    pop ax
    stc
    ret
.no:
    pop ax
    clc
    ret

; ===================================================================
;  Enemies (Goomba) - table of 8-byte records, walked with indexed
;  addressing.  Waiting enemies start when within one tile of the
;  screen; they turn at walls, walk off ledges and fall; removed when
;  they fall below the map or are far left of the camera.
; ===================================================================
update_enemies:
    pusha
    mov si,enemy_tbl
    mov cx,NUM_ENEMIES
.loop:
    mov al,[si+E_ST]
    cmp al,0
    je .wait
    cmp al,1
    je .walk
    cmp al,2
    je .flat
    jmp .next
.wait:
    mov ax,[si+E_X]
    sub ax,[cam_x]
    cmp ax,320+16
    jle .wait_go          ; was "jg .next": target too far for a short jump
    jmp .next
.wait_go:
    mov byte [si+E_ST],1
    jmp .next
.flat:
    dec word [si+E_T]
    jz .flat_go           ; was "jnz .next": target too far for a short jump
    jmp .next
.flat_go:
    mov byte [si+E_ST],3
    jmp .next
.walk:
    mov ax,[si+E_X]
    add ax,32
    cmp ax,[cam_x]
    jl .gone
    test byte [frame_cnt],1     ; 0.5 px/frame: move every second frame
    jnz .gravity
    mov ax,[si+E_X]
    mov dx,ax
    cmp byte [si+E_DIR],0
    je .gl
    inc ax
    mov dx,ax
    add dx,15
    jmp .probe
.gl:
    dec ax
    mov dx,ax
.probe:
    push ax
    mov ax,dx
    mov bx,[si+E_Y]
    add bx,8
    call tile_solid
    pop ax
    jc .turn
    mov [si+E_X],ax
    jmp .gravity
.turn:
    xor byte [si+E_DIR],1
.gravity:
    mov ax,[si+E_X]
    add ax,8
    mov bx,[si+E_Y]
    add bx,16
    call tile_solid
    jc .stand
    add word [si+E_Y],2         ; no floor: fall
    cmp word [si+E_Y],PIT_Y
    jl .next
.gone:
    mov byte [si+E_ST],3
    jmp .next
.stand:
    mov ax,[si+E_Y]
    add ax,16
    shr ax,4
    shl ax,4
    sub ax,16
    mov [si+E_Y],ax
.next:
    add si,E_SIZE
    dec cx
    jz .end
    jmp .loop
.end:
    popa
    ret

; ---------------------------------------------------------------
; check_enemies : Mario against every walking Goomba (manual 5.6).
;   stomp = Mario moving down and his feet were above the enemy's
;           upper half in the previous frame -> flat, chain points,
;           Mario bounces.   otherwise Mario is hurt.
; ---------------------------------------------------------------
check_enemies:
    pusha
    cmp byte [dying],1
    jne .chk_go1          ; was "je .end": target too far for a short jump
    jmp .end
.chk_go1:
    mov si,enemy_tbl
    mov cx,NUM_ENEMIES
.loop:
    cmp byte [si+E_ST],1
    jne .next
    mov ax,[si+E_X]
    mov [ob_x],ax
    mov ax,[si+E_Y]
    mov [ob_y],ax
    mov word [ob_w],16
    mov word [ob_h],16
    call box_overlap
    jnc .next
    cmp word [player_vy],0
    jle .hurt
    mov ax,[player_y]
    add ax,[ph]
    sub ax,[player_vy]          ; feet in the previous frame
    mov bx,[si+E_Y]
    add bx,8
    cmp ax,bx
    jg .hurt
    ; ---- stomp ----
    mov byte [si+E_ST],2
    mov word [si+E_T],FLAT_FRAMES
    mov word [player_vy],STOMP_BOUNCE
    movzx bx,byte [chain]
    cmp bx,10
    jae .oneup
    shl bx,1
    mov ax,[stomp_pts+bx]
    call add_score
    inc byte [chain]
    jmp .next
.oneup:
    call add_life               ; 11th stomp and more: +1 life
    jmp .next
.hurt:
    call hurt_player
.next:
    add si,E_SIZE
    dec cx
    jz .end
    jmp .loop
.end:
    popa
    ret

stomp_pts   dw 100,200,400,500,800,1000,2000,4000,5000,8000

; ===================================================================
;  Health rules (manual 5.7)
; ===================================================================
; hurt_player : invulnerable -> nothing; Super -> Small + 2 s blinking
;               (feet stay fixed); Small -> dies.
hurt_player:
    cmp byte [invuln],0
    jne .done
    cmp byte [health],2
    jb .die
    mov byte [health],1
    add word [player_y],16      ; shrink: feet stay where they are
    mov word [ph],16
    mov byte [invuln],INVULN_FRAMES
    ret
.die:
    call kill_mario
.done:
    ret

; kill_mario : switch to DYING (used by enemy, pit and clock)
kill_mario:
    cmp byte [health],2
    jne .small
    add word [player_y],16      ; keep the feet fixed when shrinking
.small:
    mov byte [health],0
    mov word [ph],16
    mov byte [dying],1
    ret

; ===================================================================
;  Flag pole (manual 5.4 / 5.11): points depend on the map row of
;  Mario's feet.  Rows 2-3: 5000, 4: 2000, 5: 800, 6-7: 400, 8: 100.
; ===================================================================
check_flag:
    pusha
    cmp byte [dying],1
    je .done
    cmp byte [flag_hit],1
    je .done
    mov ax,[player_x]
    add ax,8
    mov bx,[player_y]
    call get_tile
    cmp al,T_FLAG
    je .hit
    mov ax,[player_x]
    add ax,8
    mov bx,[player_y]
    add bx,[ph]
    dec bx
    call get_tile
    cmp al,T_FLAG
    jne .done
.hit:
    mov byte [flag_hit],1
    mov bx,[player_y]
    add bx,[ph]
    dec bx
    shr bx,4                    ; map row of the feet
    cmp bx,LEVEL_H-1
    jbe .row_ok
    mov bx,LEVEL_H-1
.row_ok:
    shl bx,1
    mov ax,[flag_pts+bx]
    call add_score
.done:
    popa
    ret

flag_pts    dw 5000,5000,5000,5000,2000,800,400,400,100,100,100,100

; ---------------------------------------------------------------
; update_camera (manual 5.3), once per frame after Mario has moved:
;   follow only to the right once screen x > 160, stop at MAX_CAM,
;   never move back.
; ---------------------------------------------------------------
update_camera:
    push ax
    mov ax,[player_x]
    sub ax,[cam_x]
    cmp ax,160
    jle .done
    mov ax,[player_x]
    sub ax,160
    cmp ax,MAX_CAM
    jle .cap
    mov ax,MAX_CAM
.cap:
    cmp ax,[cam_x]
    jle .done
    mov [cam_x],ax
.done:
    pop ax
    ret

; ---------------------------------------------------------------
; death_sequence (manual 5.8 step 2): Mario hops up ~45 px and falls
; off the screen with gravity and no collisions.  A pit death skips
; the hop.  Enemies, clock and keys are frozen.
; ---------------------------------------------------------------
death_sequence:
    mov byte [invuln],0
    cmp byte [death_pit],1
    je .fall_start
    mov cx,DEATH_HOLD
.hold:
    call wait_frame
    call draw_frame
    loop .hold
    mov word [player_vy],DEATH_HOP
    jmp .fall
.fall_start:
    mov word [player_vy],0
.fall:
    call wait_frame
    mov ax,[player_vy]
    add [player_y],ax
    cmp ax,MAX_FALL
    jge .draw
    inc word [player_vy]
.draw:
    call draw_frame
    cmp word [player_y],200
    jl .fall
    ret

; ---------------------------------------------------------------
; win_sequence (manual 5.11): Mario snaps to the pole, slides down to
; its base, then walks right for about a second.
; ---------------------------------------------------------------
win_sequence:
    mov ax,[player_x]
    mov bx,57*16-4              ; snap next to the pole (column 57)
    mov [player_x],bx
    mov word [player_vx],0
    mov word [player_vy],0
    mov byte [facing],1
.slide:
    call wait_frame
    mov ax,[player_y]
    add ax,[ph]
    cmp ax,9*16                 ; feet on the base block?
    jge .walk_start
    add word [player_y],2
    inc word [frame_cnt]
    call draw_frame
    jmp .slide
.walk_start:
    mov ax,9*16
    sub ax,[ph]
    mov [player_y],ax
    mov cx,35
.walk:
    call wait_frame
    cmp word [player_x],LEVEL_PIXELS-PLAYER_W
    jge .nomove
    add word [player_x],2
.nomove:
    inc word [frame_cnt]
    call draw_frame
    loop .walk
    ret
