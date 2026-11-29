; ===================================================================
;  SUPER MARIO ENGINE  -  VGA Mode 13h, NASM, .COM program
;
;  Build:  nasm -f bin mario.asm -o MARIO.COM
;  Run  :  MARIO.COM   (in DOSBox)
;
;  Files (keep together): mario.asm  level.inc  graphics.inc
;                         logic.inc  screens.inc
;
;  Controls: Left/Right (or A/D) = move, Left Shift = run,
;            Space (or Up) = jump (hold = higher), P = pause,
;            Esc = back to title / exit, Enter = select
; ===================================================================

bits 16
cpu 386
org 100h

; -------------------------------------------------------------------
;  OLD-NASM SAFE CONDITIONAL JUMPS
;  Old NASM versions only know the SHORT form of Jcc (+-127 bytes) and
;  stop with "short jump is out of range".  These macros replace every
;  conditional jump in the program by:   inverse short jump over a
;  JMP NEAR.   Same behaviour, any distance, flags are not changed.
;  (db 75h,3 = "jne +3" which skips the 3-byte  jmp near  below it)
; -------------------------------------------------------------------
%imacro je 1
    db 75h,3
    jmp near %1
%endmacro
%imacro jz 1
    db 75h,3
    jmp near %1
%endmacro
%imacro jne 1
    db 74h,3
    jmp near %1
%endmacro
%imacro jnz 1
    db 74h,3
    jmp near %1
%endmacro
%imacro jb 1
    db 73h,3
    jmp near %1
%endmacro
%imacro jc 1
    db 73h,3
    jmp near %1
%endmacro
%imacro jae 1
    db 72h,3
    jmp near %1
%endmacro
%imacro jnc 1
    db 72h,3
    jmp near %1
%endmacro
%imacro jbe 1
    db 77h,3
    jmp near %1
%endmacro
%imacro ja 1
    db 76h,3
    jmp near %1
%endmacro
%imacro jl 1
    db 7Dh,3
    jmp near %1
%endmacro
%imacro jge 1
    db 7Ch,3
    jmp near %1
%endmacro
%imacro jle 1
    db 7Fh,3
    jmp near %1
%endmacro
%imacro jg 1
    db 7Eh,3
    jmp near %1
%endmacro

    jmp start

%include "level.inc"
%include "graphics.inc"
%include "logic.inc"
%include "screens.inc"

start:
    cld
    call init_memory            ; frame buffer segment + ROM font
    call install_keyboard       ; our own INT 09h handler
    call set_video              ; VGA mode 13h + palette
    mov byte [state],ST_TITLE

; ---- main loop: jump table indexed by the state number ----
main_loop:
    cmp byte [state],ST_EXIT
    je exit_game
    movzx bx,byte [state]
    shl bx,1
    call [state_table+bx]
    jmp main_loop

exit_game:
    call remove_keyboard        ; give the keyboard back to DOS
    call text_mode
    mov ax,4C00h
    int 21h

state_table:
    dw st_title,st_playing,st_paused,st_dying
    dw st_lifelost,st_win,st_complete,st_gameover

; ---------------- DATA ----------------
draw_seg    dw 0                ; segment that all drawing goes into
fb_seg      dw 0                ; the off-screen frame buffer
font_seg    dw 0                ; 8x8 ROM font
font_off    dw 0

state       db ST_TITLE
menu_sel    db 0

; Mario (world pixels, position of his top-left corner)
player_x    dw START_X
player_y    dw START_Y
player_vx   dw 0
player_vy   dw 0
ph          dw 16               ; hitbox height: 16 Small, 32 Super
on_ground   db 1
facing      db 1
jump_lock   db 1
health      db 1                ; 1 = Small, 2 = Super, 0 = dead
invuln      db 0
dying       db 0
death_pit   db 0
flag_hit    db 0
chain       db 0                ; stomp chain counter
coins       db 0
lives       db 3
score       dd 0
score_before dd 0
bonus       dw 0
time_left   dw START_TIME
last_tick   dw 0
tick_acc    dw 0
cam_x       dw 0
frame_cnt   dw 0

; mushroom
m_active    db 0
m_x         dw 0
m_y         dw 0
m_dir       dw 1
m_vy        dw 0
; coin that pops out of a "?" block
pop_t       db 0
pop_x       dw 0
pop_y       dw 0

last_key    db 0
old_int9    dd 0
key_state   times 128 db 0

; scratch variables
rect_x      dw 0
rect_y      dw 0
rect_w      dw 0
rect_h      dw 0
rect_c      db 0
spr_x       dw 0
spr_y       dw 0
dc_col      db 0
dn_col      db 0
dn_x        dw 0
dn_y        dw 0
dn_n        dw 0
dm_col      dw 0
dm_sx0      dw 0
dm_row      dw 0
dm_i        dw 0
ob_x        dw 0
ob_y        dw 0
ob_w        dw 0
ob_h        dw 0
new_x       dw 0
new_y       dw 0
probe_x     dw 0
probe_y     dw 0
hit_row     dw 0
tb_col      dw 0
tb_row      dw 0
mu_nx       dw 0
mu_ny       dw 0
cc_i        dw 0
cc_y        dw 0
cc_h        dw 0
cc_px       dw 0
cc_py       dw 0

; text (zero-terminated)
s_h_score   db 'SCORE',0
s_h_coins   db 'COINS',0
s_h_world   db 'WORLD',0
s_h_time    db 'TIME',0
s_h_lives   db 'LIVES',0
s_h_health  db 'HEALTH',0
s_world_val db '1-1',0
s_x         db 'x',0
t_title     db 'SUPER MARIO ENGINE',0
t_sub       db 'E N G I N E',0
t_start     db 'START GAME',0
t_exit_item db 'EXIT',0
t_ctrl1     db 'ARROWS MOVE  SHIFT RUN  SPACE JUMP',0
t_ctrl2     db 'P PAUSE   ESC EXIT   ENTER OK',0
t_press_start db 'PRESS ENTER TO START',0
t_k_move    db 'MOVE   ARROWS OR A/D',0
t_k_jump    db 'JUMP   SPACE OR UP',0
t_k_run     db 'RUN    LEFT SHIFT',0
t_k_pause   db 'PAUSE  P     EXIT  ESC',0
t_k_hit     db 'HIT ? BLOCKS, AVOID PITS',0
t_k_flag    db 'REACH THE FLAG!',0
t_paused    db 'PAUSED',0
t_resume    db 'P = RESUME GAME',0
t_pause_esc db 'ESC = TITLE SCREEN',0
t_again     db 'ENTER = PLAY AGAIN',0
t_esc_exit  db 'ESC = EXIT',0
t_enter_title db 'ENTER = TITLE SCREEN',0
t_lives_c   db 'LIVES:',0
t_world     db 'WORLD 1-1',0
t_lives_left db 'LIVES LEFT',0
t_win       db 'LEVEL COMPLETE!',0
t_score     db 'SCORE',0
t_coins     db 'COINS',0
t_timeleft  db 'TIME LEFT',0
t_times50   db 'x 50 =',0
t_bonus     db 'TIME BONUS +',0
t_final     db 'FINAL SCORE',0
t_press_enter db 'PRESS ENTER TO CONTINUE',0
t_over      db 'GAME OVER',0
t_final_score db 'FINAL SCORE:',0
t_coins_c   db 'COINS:',0
t_time_c    db 'TIME:',0
t_press_title db 'PRESS ENTER FOR THE TITLE',0
msg_memory  db 'Not enough memory.',13,10,'$'
