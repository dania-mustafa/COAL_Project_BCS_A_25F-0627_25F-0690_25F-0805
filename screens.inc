; ===================================================================
;  SCREENS.INC  -  the game state handlers (manual 5.12)
;  The main loop calls the handler of the current state through a jump
;  table (state_table in mario.asm).  A handler runs until the state
;  changes and then returns to the main loop.
; ===================================================================

; ---------------------------------------------------------------
; draw_title : title picture into the frame buffer (Figure 1)
; ---------------------------------------------------------------
draw_title:
    pusha
    call clear_fb               ; sky, bottom 8 rows black
    RECT 0,0,320,16,C_BLACK
    ; ground with two pits
    RECT 0,160,320,32,C_SOIL
    RECT 0,160,320,5,C_GRASS
    RECT 80,160,32,40,C_BLACK
    RECT 176,160,32,40,C_BLACK
    ; pipe (2 tiles high)
    mov word [spr_x],240
    mov word [spr_y],128
    mov al,6
    call draw_tile
    mov word [spr_x],256
    mov al,7
    call draw_tile
    mov word [spr_x],240
    mov word [spr_y],144
    mov al,8
    call draw_tile
    mov word [spr_x],256
    mov al,9
    call draw_tile
    ; flag pole
    RECT 298,40,3,120,C_WHITE
    RECT 295,36,9,6,C_YELLOW
    RECT 301,46,19,10,C_RED
    RECT 293,152,12,8,C_GRAY
    ; characters
    mov word [spr_x],48
    mov word [spr_y],144
    call draw_mario_small
    mov word [spr_x],136
    mov word [spr_y],144
    call draw_goomba
    ; message box: which keys to press
    PANEL 32,20,256,104
    TEXT 89,31,C_BRICK_DK,t_title
    TEXT 88,30,C_YELLOW,t_title
    TEXT 80,46,C_WHITE,t_press_start
    TEXT 64,62,C_LGREEN,t_k_move
    TEXT 64,72,C_LGREEN,t_k_jump
    TEXT 64,82,C_LGREEN,t_k_run
    TEXT 64,92,C_LGREEN,t_k_pause
    TEXT 64,102,C_LGREEN,t_k_hit
    TEXT 100,113,C_YELLOW,t_k_flag
    call copy_fb
    popa
    ret

; ---------------------------------------------------------------
; state TITLE : Enter starts the game, Esc leaves it.
; ---------------------------------------------------------------
st_title:
    call draw_title
    mov byte [last_key],0
.loop:
    call wait_frame
    mov al,[last_key]
    mov byte [last_key],0
    cmp al,SC_ENTER
    je .enter
    cmp al,SC_ESC
    je .exit
    jmp .loop
.enter:
    call reset_game             ; NewGame: score 0, lives 3
    mov byte [state],ST_PLAYING
    ret
.exit:
    mov byte [state],ST_EXIT
    ret

; ---------------------------------------------------------------
; state PLAYING : the frame order of manual 5.13
; ---------------------------------------------------------------
st_playing:
    mov byte [last_key],0
    call sync_clock
.frame:
    call wait_frame             ; 1. wait for the next tick
    mov al,[last_key]           ; 2. keys (P / Esc)
    mov byte [last_key],0
    cmp al,SC_P
    je .pause
    cmp al,SC_ESC
    je .title
    call update_player          ; 3. Mario: speed, gravity, jump, tiles
    call update_mushroom        ; 4. mushroom, enemies
    call update_enemies
    call check_map_coins        ; 5. Mario against coins, enemies, blocks
    call check_enemies
    call update_clock           ; 6. clock and invulnerability
    call update_invuln
    call check_flag             ; 7. flag pole
    call update_camera          ; 8. camera
    inc word [frame_cnt]
    call draw_frame             ; 9-10. draw, copy to video memory
    cmp byte [dying],1
    je .die
    cmp byte [flag_hit],1
    je .win
    jmp .frame
.pause:
    mov byte [state],ST_PAUSED
    ret
.title:
    mov byte [state],ST_TITLE
    ret
.die:
    mov byte [state],ST_DYING
    ret
.win:
    mov byte [state],ST_WIN
    ret

; ---------------------------------------------------------------
; state PAUSED : picture stays visible with "PAUSED" on it;
;                everything and the clock are frozen.
; ---------------------------------------------------------------
st_paused:
    call draw_world
    PANEL 72,66,176,64
    TEXT 136,78,C_YELLOW,t_paused
    TEXT 100,94,C_WHITE,t_resume
    TEXT 88,108,C_LGREEN,t_pause_esc
    call copy_fb
    mov byte [last_key],0
.wait:
    call wait_frame
    mov al,[last_key]
    mov byte [last_key],0
    cmp al,SC_P
    je .resume
    cmp al,SC_ESC
    je .title
    jmp .wait
.resume:
    call sync_clock             ; the time spent in PAUSE does not count
    mov byte [state],ST_PLAYING
    ret
.title:
    mov byte [state],ST_TITLE
    ret

; ---------------------------------------------------------------
; state DYING : death animation, then lives - 1
; ---------------------------------------------------------------
st_dying:
    call death_sequence
    dec byte [lives]
    cmp byte [lives],0
    je .over
    mov byte [state],ST_LIFELOST
    ret
.over:
    mov byte [state],ST_GAMEOVER
    ret

; ---------------------------------------------------------------
; state LIFE LOST : "WORLD 1-1 / Mario x N / LIVES LEFT" for 2 seconds,
; then the level restarts (map, enemies, clock, Small Mario).
; ---------------------------------------------------------------
st_lifelost:
    call clear_black
    TEXT 124,50,C_WHITE,t_world
    mov word [spr_x],112
    mov word [spr_y],88
    call draw_mario_small
    TEXT 144,92,C_WHITE,s_x
    movzx eax,byte [lives]
    mov ch,2
    mov cl,C_WHITE
    mov dx,160
    mov bx,92
    call draw_num
    TEXT 120,130,C_YELLOW,t_lives_left
    call copy_fb
    mov bx,LIFE_LOST_TICKS
    call wait_ticks
    call reset_life
    mov byte [state],ST_PLAYING
    ret

; ---------------------------------------------------------------
; state WIN SEQUENCE : slide down the pole, walk, then LEVEL COMPLETE
; ---------------------------------------------------------------
st_win:
    call win_sequence
    mov byte [state],ST_COMPLETE
    ret

; ---------------------------------------------------------------
; state LEVEL COMPLETE (Figure 10): time left x 50 is added to the score
; ---------------------------------------------------------------
st_complete:
    call draw_world             ; level picture + HUD (score before the bonus)
    mov eax,[score]
    mov [score_before],eax
    mov ax,[time_left]
    mov cx,50
    mul cx                      ; DX:AX = time left * 50 (at most 15000)
    mov [bonus],ax
    call add_score
    RECT 24,20,272,164,C_YELLOW ; box over the picture, HUD stays visible
    RECT 26,22,268,160,C_BLACK
    TEXT 100,28,C_YELLOW,t_win
    TEXT 48,56,C_WHITE,t_score
    mov eax,[score_before]
    mov ch,6
    mov cl,C_WHITE
    mov dx,144
    mov bx,56
    call draw_num
    TEXT 48,72,C_WHITE,t_coins
    TEXT 144,72,C_WHITE,s_x
    movzx eax,byte [coins]
    mov ch,2
    mov cl,C_WHITE
    mov dx,160
    mov bx,72
    call draw_num
    TEXT 48,88,C_WHITE,t_timeleft
    movzx eax,word [time_left]
    mov ch,3
    mov cl,C_WHITE
    mov dx,144
    mov bx,88
    call draw_num
    TEXT 176,88,C_WHITE,t_times50
    movzx eax,word [bonus]
    mov ch,5
    mov cl,C_WHITE
    mov dx,232
    mov bx,88
    call draw_num
    TEXT 48,104,C_WHITE,t_bonus
    movzx eax,word [bonus]
    mov ch,5
    mov cl,C_WHITE
    mov dx,152
    mov bx,104
    call draw_num
    TEXT 48,128,C_YELLOW,t_final
    mov eax,[score]
    mov ch,6
    mov cl,C_YELLOW
    mov dx,144
    mov bx,128
    call draw_num
    TEXT 88,148,C_LGREEN,t_again
    TEXT 120,164,C_LGREEN,t_esc_exit
    call copy_fb
    call wait_choice
    cmp al,SC_ESC
    je .exit
    call reset_game             ; play again: new game
    mov byte [state],ST_PLAYING
    ret
.exit:
    mov byte [state],ST_EXIT
    ret

; ---------------------------------------------------------------
; state GAME OVER (Figure 11): final score; Enter returns to the title
; ---------------------------------------------------------------
st_gameover:
    call draw_world             ; level picture + HUD behind the box
    RECT 24,20,272,160,C_RED
    RECT 26,22,268,156,C_BLACK
    TEXT 124,48,C_LRED,t_over
    TEXT 84,84,C_WHITE,t_final_score
    mov eax,[score]
    mov ch,6
    mov cl,C_WHITE
    mov dx,188
    mov bx,84
    call draw_num
    TEXT 92,108,C_YELLOW,t_coins_c
    movzx eax,byte [coins]
    mov ch,2
    mov cl,C_YELLOW
    mov dx,148
    mov bx,108
    call draw_num
    TEXT 172,108,C_YELLOW,t_time_c
    movzx eax,word [time_left]
    mov ch,3
    mov cl,C_YELLOW
    mov dx,220
    mov bx,108
    call draw_num
    TEXT 80,136,C_LGREEN,t_enter_title
    TEXT 120,152,C_LGREEN,t_esc_exit
    call copy_fb
    call wait_choice
    cmp al,SC_ESC
    je .exit
    mov byte [state],ST_TITLE
    ret
.exit:
    mov byte [state],ST_EXIT
    ret

; wait_choice : wait until Enter or Esc is pressed; AL = SC_ENTER / SC_ESC
wait_choice:
    mov byte [last_key],0
.wait:
    call wait_frame
    mov al,[last_key]
    mov byte [last_key],0
    cmp al,SC_ENTER
    je .done
    cmp al,SC_ESC
    jne .wait
.done:
    ret
