100 REMark BEEP length,pitch ... : a length in 72 millionths of a second, and a larger pitch is lower.
110 REMark With more numbers it slides between two pitches, by a step, every so often.
120 MODE 4
123 WINDOW #0,480,30,16,222: PAPER #0,0: BORDER #0,0: INK #0,4: CLS #0
125 WINDOW #2,480,200,16,14: PAPER #2,0: BORDER #2,0: INK #2,4: CLS #2
127 WINDOW 480,200,16,14: PAPER 0: BORDER 1,2: CLS: CSIZE 2,0
130 INK 7: PRINT "A scale"
140 RESTORE
150 FOR n=1 TO 8
160   READ p
170   BEEP 3000,p: PAUSE 14
180 END FOR n
190 PRINT "A siren"
200 BEEP 28000,5,40,300,1: PAUSE 100: BEEP
210 PRINT "A laser"
220 FOR n=1 TO 4: BEEP 2800,1,60,40,3: PAUSE 14
230 PRINT "Noise"
240 BEEP 14000,20,60,20,4,0,8,8: PAUSE 50: BEEP
250 PRINT \"Press a key"
260 k$=INKEY$(-1)
270 LRUN mdv1_boot
280 DATA 33,28,24,22,18,15,12,11
