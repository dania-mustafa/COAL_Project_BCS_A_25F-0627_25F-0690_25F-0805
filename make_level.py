import sys
W,H=60,12
g=[['.']*W for _ in range(H)]
# ground rows 10,11 with pits
pits=[(21,23),(40,42)]
for c in range(W):
    if any(a<=c<=b for a,b in pits): continue
    g[10][c]='#'; g[11][c]='#'
def put(r,c,ch): g[r][c]=ch
# bricks / question blocks (B brick, Q coin block, M mushroom block)
for c,ch in zip(range(9,14),"BQBMB"): put(6,c,ch)
put(5,16,'Q')
for c,ch in zip(range(44,49),"BQBMB"): put(6,c,ch)
# pipes: a b top, c d body
put(8,27,'a');put(8,28,'b');put(9,27,'c');put(9,28,'d')
put(7,34,'a');put(7,35,'b')
for r in (8,9): put(r,34,'c');put(r,35,'d')
# free coins
for c in (21,22,23): put(7,c,'o')
for c in (30,31,32): put(8,c,'o')
for c in (40,41,42): put(7,c,'o')
put(8,4,'o');put(8,6,'o')
# stairs
for i,c in enumerate(range(49,53)):
    for r in range(9-i,10): put(r,c,'S')
# flag
for r in range(2,9): put(r,57,'F')
put(9,57,'S')
code={'.':0,'#':1,'B':2,'Q':3,'M':4,'E':5,'a':6,'b':7,'c':8,'d':9,'S':10,'o':11,'F':12}
out=[]
out.append("; ===================================================================")
out.append(";  LEVEL.INC - level 1-1 (60 x 12 tiles, 960 x 192 pixels)  [generated]")
out.append(";  Tile codes (manual Appendix A.2):")
out.append(";   0 sky  1 ground  2 brick  3 ?-coin  4 ?-mushroom  5 empty block")
out.append(";   6/7 pipe top L/R  8/9 pipe body L/R  10 stair  11 coin  12 flag pole")
out.append(";  Row 0 is the HUD, ground is rows 10-11, Mario stands on row 9.")
out.append(";  map_orig is never changed; 'map' is the working copy.")
out.append("; ===================================================================")
out.append("LEVEL_W         equ 60")
out.append("LEVEL_H         equ 12")
out.append("MAP_SIZE        equ LEVEL_W*LEVEL_H")
out.append("")
out.append("map_orig:")
for r in range(H):
    out.append("    db "+",".join(str(code[ch]) for ch in g[r])+"        ; row %d"%r)
out.append("map:")
out.append("    times MAP_SIZE db 0")
out.append("")
out.append("; Enemy start table: x, y, state, direction, timer (8 bytes each)")
out.append("; state 0 = waiting, 1 = walking, 2 = flattened, 3 = gone")
out.append("NUM_ENEMIES     equ 5")
out.append("enemy_init:")
for col in (16,25,31,37,46):
    out.append("    dw %d,144 \n    db 0,0 \n    dw 0"%(col*16))
out.append("enemy_tbl:")
out.append("    times NUM_ENEMIES*8 db 0")
open(sys.argv[1],'w').write("\n".join(out)+"\n")
for r in g: print(''.join(r))
