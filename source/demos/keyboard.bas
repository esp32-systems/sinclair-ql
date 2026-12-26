100 REMark INKEY$ gives characters, and KEYROW the keys that are down.
110 MODE 4
113 WINDOW #0,480,30,16,222: PAPER #0,0: BORDER #0,0: INK #0,4: CLS #0
115 WINDOW #2,480,200,16,14: PAPER #2,0: BORDER #2,0: INK #2,4: CLS #2
117 WINDOW 480,200,16,14: PAPER 0: BORDER 1,2: CLS: CSIZE 2,0
120 INK 7: PRINT "Type something. The cursor keys and"\"SPACE move the square. ESC goes back."
130 x=220: y=90
140 BLOCK 16,10,x,y,4
150 REPeat again
160   k$=INKEY$(1)
170   IF k$=CHR$(27): EXIT again
180   IF CODE(k$)>32 AND CODE(k$)<127
190     INK 4: AT 4,2: PRINT "Character ";CODE(k$);" is ";k$;"   "
200   END IF
210   r=KEYROW(1): ox=x: oy=y
220   IF r && 2: x=x-8
230   IF r && 16: x=x+8
240   IF r && 4: y=y-4
250   IF r && 128: y=y+4
260   IF r && 64: x=220: y=90
270   IF x<0: x=0
280   IF x>456: x=456
290   IF y<60: y=60
300   IF y>184: y=184
310   IF x<>ox OR y<>oy: BLOCK 16,10,ox,oy,0: BLOCK 16,10,x,y,4
320 END REPeat again
330 LRUN mdv1_boot
