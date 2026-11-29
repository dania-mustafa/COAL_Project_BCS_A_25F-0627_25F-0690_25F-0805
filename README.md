# COAL Project — Super Mario Engine (16-bit DOS)

**Course:** Computer Organization & Assembly Language (COAL)

**Team members:**

| Roll Number | Modules |
|-------------|---------|
| Dania Mustafa | 25F-0627 | Graphics module (graphics.inc): VGA Mode 13h, palette, frame buffer, rectangles, sprites, ROM-font text, HUD |
| 25F-0690 | Game logic (logic.inc): keyboard ISR, timing, physics, tile collision, blocks, mushroom, Goombas, scoring, camera |
| 25F-0805 | Screens & integration (mario.asm, screens.inc): main loop, state machine, title/pause/win/game-over screens, build, testing |

---

## 1. What the project is

A playable recreation of the **World 1-1 style level from Super Mario Bros.**, written in **NASM assembly** as a **DOS .COM program**. It runs in **VGA Mode 13h (320×200, 256 colours)** inside DOSBox.

The program implements:
- a 60×12 tile scrolling level (960×192 pixels),
- Mario (Small and Super states),
- Goomba enemies with stomp chains,
- "?" blocks with coins and a mushroom power-up,
- pits, pipes, stairs, and a flag pole,
- a timer keeping track of the seconds played, and the rest of the seconds are added to bonus,
- a full game-state machine: Title → Playing → Paused → Dying → Life Lost → Win → Level Complete → Game Over → Exit.

## 2. Build and run in DOSBox

nasm -f bin mario.asm -o MARIO.COM
MARIO.COM

### Course Information

Course: Computer Organization and Assembly Language Lab (EL2003)

Project: Super Mario Engine

Semester: Fall 2026

Institution: FAST-NUCES, CFD Campus