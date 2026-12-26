; SPDX-License-Identifier: AGPL-3.0-or-later
;
; Replacement boot ROM for the Ensoniq Mirage, written from docs/SPEC.md alone.
; "Spec n.n" in a comment is a section of that document.
;
; Entry points sit at fixed addresses, so the code is laid out in address order
; with an ORG at each one. Bodies that do not fit before the next entry point
; live in a free area and are reached by a jump. tables.asm, made by
; gen_tables.py, supplies $F77D-$FC7D. build.py checks every fixed address and
; rejects overlaps.

; ---------------------------------------------------------------- hardware ----

ACIACTL equ     $E100           ; 6850 control/status

VPORTB  equ     $E200           ; 6522
VDDRB   equ     $E202           ; followed by the direction of port A
VT1CL   equ     $E204
VT2CL   equ     $E208
VT2CH   equ     $E209
VACR    equ     $E20B           ; followed by the PCR
VIER    equ     $E20E
VPORTA  equ     $E20F           ; port A without handshake

FILTDAC equ     $E418           ; filter DAC, voice 0. Strobes, relative to it:
CUTOFF  equ     -8              ;   cutoff
RESON   equ     -16             ;   resonance
BOTH    equ     -24             ;   both

FDCCMD  equ     $E800           ; WD1772 command (write), status (read)
FDCTRK  equ     $E801
FDCSEC  equ     $E802
FDCDAT  equ     $E803

DOC     equ     $EC00
DOCPTR  equ     DOC+$80         ; wavetable pointer, per oscillator
DOCCTL  equ     DOC+$A0         ; control
DOCBANK equ     DOC+$C0         ; bank, table size, resolution
DOCINT  equ     DOC+$E0
DOCOSC  equ     DOC+$E1
DOCADC  equ     DOC+$E2

; port B values; bit 4 is the drive, active low
PBOFF   equ     $30             ; motor off, quarter 0, A/D input 0
PBMOTOR equ     $10
PBDISK  equ     $40
DIGOFF  equ     $18             ; port A: both digits off

; WD1772 commands: no spin-up sequence, 6 ms steps
CRESTOR equ     $0C             ; restore, verify
CSEEK   equ     $1C             ; seek, verify
CSEEKNV equ     $18             ; seek, no verify
CSTEPIN equ     $58             ; step in, update track register
CSTEPOU equ     $78             ; step out, update track register
CREAD   equ     $88             ; read sector
CWRITE  equ     $A8             ; write sector
CWRTRK  equ     $FC             ; write track after the settling delay
CFORCE  equ     $D0             ; force interrupt, without INTRQ

TICK    equ     5000            ; 2.5 ms of timer 2

; --------------------------------------------------------------------- RAM ----

PBLOCK  equ     $8000           ; parameter block (spec 4)
LASTCMD equ     $8000
RETRY   equ     $8001
TRACK   equ     $8002
SECTOR  equ     $8003
BUFFER  equ     $8004
RESULT  equ     $8006
ERRCODE equ     $8007
OSIRQ   equ     $8008
OSFIRQ  equ     $800B
OSENTRY equ     $800E
OSCONF  equ     $8011           ; the saved configuration
CONFLEN equ     29

BOOTSTK equ     $BF80
BLINK   equ     $BF80           ; scan counter of the display routine
DIGITS  equ     $BF8A           ; left and right patterns

SCRATCH equ     $7E00           ; last 512 bytes of a quarter
WINEND  equ     $8000

; ------------------------------------------------------------------- reset ----

; Spec 5.2. A cartridge with 00..0F at $C000 gets control at $C010 before any
; device is touched. No RAM or stack is used.

        org     $F000
reset   orcc    #$50
        ldx     #$C000
        clra
1       cmpa    ,x+
        lbne    cold
        inca
        cmpa    #16
        bne     1B
        jmp     ,x              ; X is now $C010

; -------------------------------------------------------- disk primitives ----

; One WD1772 command each (spec 6.2). A primitive never returns by itself: it
; waits or moves bytes for ever, and the NMI at the end of the command returns
; to its caller through cmddone. Nothing may be on the stack while it waits.
; SYNC, with IRQ and FIRQ masked by the caller, waits for DRQ.

; Verify sector: read it and drop the data. The last byte stays in the WD1772.
        org     $F013
verify  lda     SECTOR
        sta     FDCSEC
        lda     #CREAD
        sta     LASTCMD
        sta     FDCCMD
1       sync
        lda     FDCDAT
        bra     1B

; Fill sector with the byte at X.
        org     $F037
fillsec lda     SECTOR
        sta     FDCSEC
        ldb     ,x
        lda     #CWRITE
        sta     LASTCMD
        sta     FDCCMD
1       sync
        stb     FDCDAT
        bra     1B

; Write track from X upwards.
        org     $F058
wrtrack lda     #CWRTRK
        bra     wrstart

        org     $F066
restore lda     #CRESTOR
type1   sta     LASTCMD
        sta     FDCCMD
waitnmi bra     waitnmi

        org     $F07D
stepin  lda     #CSTEPIN
        bra     type1

        org     $F086
stepout lda     #CSTEPOU
        bra     type1

; Force interrupt. This command has no NMI, so wait for the busy bit. The delay
; covers the 64 cycles during which the status is not yet valid.
        org     $F08F
force   lda     #CFORCE
        sta     LASTCMD
        sta     FDCCMD
        ldb     #32
1       decb
        bne     1B
2       ldb     FDCCMD
        bitb    #1
        bne     2B
        stb     RESULT
        rts

; ------------------------------------------------------------------- delay ----

; Spec 6.3: 16 cycles for each count in Y.
        org     $F0A7
delay   leay    -1,y            ; 5
        brn     delay           ; 3
        lbrn    delay           ; 5
        bne     delay           ; 3
        rts

; Read sector SECTOR to the buffer. X ends after the last byte.
rdprim  ldx     BUFFER
        lda     SECTOR
        sta     FDCSEC
        lda     #CREAD
        sta     LASTCMD
        sta     FDCCMD
1       sync
        lda     FDCDAT
        sta     ,x+
        bra     1B

; Write sector SECTOR from the buffer. X ends after the last byte.
wrprim  ldx     BUFFER
        lda     SECTOR
        sta     FDCSEC
        lda     #CWRITE
wrstart sta     LASTCMD         ; write track joins here
        sta     FDCCMD
1       sync
        lda     ,x+
        sta     FDCDAT
        bra     1B

; -------------------------------------------------------------- cold start ----

; Spec 5.3. Nothing is assumed about the registers or the devices. Any disk
; command is stopped first, because its NMI would use a stack that is not set
; up yet.

        org     $F0F0
cold    orcc    #$50
        lda     #CFORCE
        sta     FDCCMD
        ldd     #PBOFF*256+$1F
        sta     VPORTB
        stb     VDDRB
        lds     #BOOTSTK

        clra                    ; all filters to cutoff 0, resonance 0
        clrb
        ldu     #FILTDAC
1       jsr     filter
        cmpu    #FILTDAC+8
        bne     1B

        lda     #PBOFF+3        ; fill the four quarters of sample RAM
2       sta     VPORTB
        ldx     #0
        jsr     fillwin
        deca
        cmpa    #PBOFF
        bhs     2B

bootry  jsr     initdev
        jsr     motoron
        lda     VPORTB
        bita    #PBDISK
        beq     nodisk
        jsr     loados          ; leaves Z set if all went well
        bne     badload
        jsr     motoroff

; Spec 5.4: the state the OS starts with. initdev did the parts that stay put.
        ldd     #$0395          ; ACIA: master reset, then 8N1, receive interrupt
        sta     ACIACTL
        stb     ACIACTL
        lda     #$7F
        sta     VIER
        jsr     starttk         ; timer 2 and IER $A6
        lda     #$E8
        tfr     a,dp
        lds     #BOOTSTK
        jmp     OSENTRY

nodisk  ldx     #$2A7A          ; "nd"
        lda     #7
        bra     showerr
badload ldx     #$387A          ; "ud"
        lda     #6
showerr sta     ERRCODE
        stx     DIGITS
        jsr     motoroff
        clr     BLINK
        ldb     #128            ; scans of 8.2 ms: 1.05 s, four blinks
1       pshs    b
        jsr     scan
        puls    b
        decb
        bne     1B
        bra     bootry

; ----------------------------------------------------------------- silence ----

; Spec 6.5: halt all 32 oscillators, then drain the interrupt queue.
        org     $F1BB
silence ldx     #DOCPTR
        ldd     #$1063          ; pointer $10, control $63
1       sta     ,x
        stb     DOCCTL-DOCPTR,x
        leax    1,x
        cmpx    #DOCPTR+32
        bne     1B
        ldb     #32
2       lda     DOCINT
        ldy     #11             ; with the loop, about 200 cycles
        jsr     delay
        decb
        bne     2B
        rts

; Devices to the state of spec 5.4, every interrupt source off, and a clear
; parameter block.
initdev lda     #$7F
        sta     VIER
        lda     #3
        sta     ACIACTL         ; held in reset until the hand-off
        lda     FDCCMD          ; release INTRQ
        lda     #DIGOFF
        sta     VPORTA
        lda     #PBOFF
        sta     VPORTB
        ldd     #$1F1F
        std     VDDRB           ; ports B and A
        ldd     #$CC0E
        std     VACR            ; ACR and PCR
        clra
        clrb
        std     VT1CL           ; latch 0, start: the MIDI clock on PB7

        ldx     #PBLOCK
        bsr     clear8
        lda     #$FF
        sta     DOCOSC
        ldx     #DOC
1       bsr     clear8
        cmpx    #DOC+$80
        bne     1B
        ldx     #DOCBANK
2       bsr     clear8
        cmpx    #DOCBANK+32
        bne     2B
        bra     silence

; Clear 8 bytes from X upwards. Changes A, B.
clear8  clra
        ldb     #8
1       sta     ,x+
        decb
        bne     1B
        rts

; Fill from X to the end of the sample RAM window with $7F. Preserves A, B.
fillwin pshs    d
        ldd     #$7F7F
1       std     ,x++
        std     ,x++
        cmpx    #WINEND
        bne     1B
        puls    d,pc

; ------------------------------------------------------------- load the OS ----

; Spec 5.3, step 8. Returns with Z set if everything was read. The parameter
; block is clear on entry, so this starts at track 0, sector 0.

loados  jsr     restore         ; a failure here shows up in the seek
        jsr     seek
        bne     9F

; Track 0 sector 0 would overwrite the parameter block. Read it where the next
; sector goes, and move bytes 8 onwards down.
        ldx     #PBLOCK+$400
        stx     BUFFER
        jsr     rdsec
        bne     9F
        ldx     #PBLOCK+$408
        ldu     #PBLOCK+8
        ldy     #$400-8
        jsr     copy
        ldx     #PBLOCK+$400
        bra     3F

1       jsr     seek            ; a new track
        bne     9F
        lda     TRACK
        cmpa    #11
        beq     config
        clr     SECTOR
        cmpa    #2
        blo     2F
        lda     #5              ; tracks 2 to 10 hold OS code in sector 5 only
        sta     SECTOR
2       jsr     rdsec
        bne     9F
3       stx     BUFFER          ; the next sector follows on
        inc     SECTOR
        lda     SECTOR
        cmpa    #5
        bls     2B
        inc     TRACK
        bra     1B

config  ldx     #SCRATCH
        stx     BUFFER
        dec     SECTOR          ; from 6 to 5
        jsr     rdsec
        bne     9F
        ldx     #SCRATCH
        ldu     #OSCONF
        ldy     #CONFLEN
        jsr     copy
        ldx     #SCRATCH        ; put sample RAM back
        jsr     fillwin
        clra                    ; Z set
9       rts

; ----------------------------------------------------------------- display ----

; Spec 6.6: one scan of the 8 segments, blinking. The counter at BLINK needs no
; initial value. Its bit 4 gives 16 scans on, 16 off: 0.13 s each.
        org     $F33C
scan    ldb     BLINK
        inc     BLINK
        bitb    #$10
        beq     1F
        clra                    ; dark half of the blink
        clrb
        bra     2F
1       ldd     DIGITS
2       pshs    d               ; left, right: the next segment is in bit 7
        clrb                    ; segment number
3       tfr     b,a
        ora     #DIGOFF
        lsl     ,s
        bcc     4F
        anda    #$F7            ; left digit on
4       lsl     1,s
        bcc     5F
        anda    #$EF            ; right digit on
5       sta     VPORTA
        ldy     #125            ; 1 ms
        jsr     delay
        incb
        cmpb    #8
        bne     3B
        lda     #DIGOFF
        sta     VPORTA
        puls    d,pc

; ------------------------------------------------------- disk with retries ----

; Spec 6.2. Stack below the return address, at most: U 2, return to here 2,
; nudge's track 1 and its own return 2, NMI frame 12 = 19 bytes.

        org     $F448
rdsec   pshs    u
        ldu     #rdprim

; Run the primitive at U up to 10 times. If it still fails, move the head away
; and back and try once more. Each primitive restarts from BUFFER.
retry   lda     #10
        sta     RETRY
1       jsr     ,u
        beq     2F
        dec     RETRY
        bne     1B
        bsr     nudge
        jsr     ,u
2       puls    u,pc

        org     $F476
wrsec   pshs    u
        ldu     #wrprim
        bra     retry

; Head one track away and back: outwards, or inwards from track 0.
nudge   lda     FDCTRK
        pshs    a
        deca
        bpl     1F
        lda     #1
1       ldb     #CSEEKNV
        bsr     seekto
        puls    a
        ldb     #CSEEK
        bra     seekto

        org     $F4A4
seek    bsr     seek1
        beq     1F
        jsr     restore
        bra     seek1
1       rts

seek1   lda     TRACK
        ldb     #CSEEK
seekto  sta     FDCDAT          ; primitive: seek command B, to track A
        tfr     b,a
        jmp     type1

; ------------------------------------------------------------------- motor ----

        org     $F4C6
motoron lda     VPORTB
        anda    #$FF-PBMOTOR
        sta     VPORTB
        ldy     #62500          ; 0.5 s
        jmp     delay

        org     $F4D6
motoroff lda    VPORTB
        ora     #PBMOTOR
        sta     VPORTB
        rts

; ------------------------------------------------------------------- timer ----

; Spec 6.4. The OS's IRQ handler jumps here with DP = $80.
        org     $F4DF
tick    lda     #$13
        sta     VT2CH           ; restarts the timer, clears its interrupt
        andcc   #$BF            ; let MIDI in
        setdp   $80
        com     <$2E
        beq     1F
        dec     <$2F
        bra     2F
1       dec     <$30
        inc     <$36
2       dec     <$33
        tst     <$31
        beq     3F
        dec     <$31
3       tst     <$32
        beq     4F
        dec     <$32
4       tst     <$37
        beq     5F
        dec     <$37
5       ldx     <$34
        beq     6F
        leax    -1,x
        stx     <$34
6       rti
        setdp   -1

; ------------------------------------------------------------------- pitch ----

        org     $F514
        jmp     pitch

        org     $F52D
starttk ldd     #TICK
        stb     VT2CL
        sta     VT2CH
        ldd     #$A680
        sta     VIER
        tfr     b,dp
        rts

; --------------------------------------------------------------- quiet I/O ----

; Spec 6.5. The order matters.
        org     $F541
quiet   lda     #$7F
        sta     VIER
        lda     #3
        sta     ACIACTL
        clra
        sta     VPORTB
        lda     #PBOFF
        sta     VPORTB
        lda     #DIGOFF
        sta     VPORTA
        rts

        org     $F55B
        jmp     copy

        org     $F564
        jmp     exchang

; ------------------------------------------------------------- calibration ----

; Spec 6.5. X = FILTDAC + voice, U = the voice's record.
;
; With resonance at maximum the filter is an oscillator, and the owner hears this
; search: it must be one smooth glide. The cutoff starts at FIRST and moves one
; step at a time, down while 4 periods are shorter than 6,600 cycles, up while they
; are longer. When that changes, one of the last two values is the nearest. At
; either end of the range the search stops there.
;
; Each step lasts 5 periods, 1 to settle and 4 to measure. Time is counted in
; polls of the A/D, which take 31 cycles before a rise and 33 before a fall, so 32
; on average, and each of the 8 edges adds 10. The count wraps after 2.1 s: then
; the filter is not oscillating, and the offset is 0. A shorter wait would fail far
; below nominal, where the oscillation takes more than 1.5 s to build up.
;
; The code must be one block, from calbeg to calend, that calls nothing.

NOMINAL equ     $7A
FIRST   equ     $B0             ; first cutoff value
HIGHEST equ     $F9             ; last value whose offset fits a signed byte
TARGET  equ     204             ; polls: (6600 - 80) / 32
OFFSET  equ     $18             ; in the voice's record

        org     $F571
calbeg
calib   lda     #PBMOTOR        ; motor off, quarter 0, A/D on the voice mix
        sta     VPORTB
        lda     #$FF
        sta     ,x
        sta     RESON,x
        ldd     #FIRST
        tfr     d,y             ; a small number: no count yet
        pshs    d,y             ; 0 = direction (1, -1, 0 = none yet),
                                ; 1 = value, 2 = count of the value before
calstep stb     1,s
        stb     ,x
        stb     CUTOFF,x
        ldb     #2*5            ; half periods to go; even: wait for a rise
calhalf cmpb    #2*4
        bne     1F
        ldy     #0              ; settled: measure from here
1       exg     a,a             ; 8  only to pass time
        leay    1,y             ; 5
        beq     calnone         ; 3
        lda     DOCADC          ; 5
        bitb    #1              ; 2
        beq     2F              ; 3
        coma                    ; 2  $6F becomes $90
2       cmpa    #$90            ; 2
        blo     1B              ; 3
        decb
        bne     calhalf

        lda     #1              ; A = the direction away from the target
        cmpy    #TARGET
        blo     3F
        nega
3       cmpa    ,s
        beq     calpast         ; the way we came: the target is behind us
        nega
        sta     ,s
        sty     2,s
        ldb     1,s
        addb    ,s
        cmpb    #HIGHEST        ; -1 is higher too
        bls     calstep         ; else the end of the range: the code below
                                ; then keeps this value

calpast tfr     y,d             ; the target is between the last two counts. If
        addd    2,s             ; it is above their middle, the higher count is
        subd    #2*TARGET       ; nearer: this one if going down, else the last
        ldb     1,s
        rora                    ; bit 7 = above the middle
        eora    ,s              ; bit 7 = 0: this one
        bpl     caldone
        subb    ,s
        bra     caldone

calnone ldb     #NOMINAL
caldone subb    #NOMINAL
        stb     OFFSET,u
        clra
        sta     ,x
        sta     BOTH,x
        puls    d,y,pc
calend                          ; first address after the code

; ------------------------------------------------------------- voice setup ----

        org     $F5E7
        jmp     filter

; Spec 6.5: frequencies. The arguments go off the stack while interrupts are
; masked, and the return address waits in U.
        org     $F5F1
freqs   orcc    #$50
        puls    u
        puls    d               ; oscillators 2 and 3
        stb     $02-$7F,x
        sta     $22-$7F,x
        stb     $03-$7F,x
        sta     $23-$7F,x
        puls    d               ; oscillators 0 and 1
        stb     $00-$7F,x
        sta     $20-$7F,x
        stb     $01-$7F,x
        sta     $21-$7F,x
        andcc   #$AF
        jmp     ,u

; Spec 6.5: volumes. Y = DOC + $7F + 4 x voice.
        org     $F6DD
volumes orcc    #$50
        ldd     2,s
        sta     $40-$7F,y
        sta     $41-$7F,y
        stb     $42-$7F,y
        stb     $43-$7F,y
        puls    d               ; the return address replaces the arguments
        std     ,s
        andcc   #$AF
        rts

; ---------------------------------------------------- bodies that moved here ----

        org     $FC7E

; Command completion, the NMI handler (spec 6.1). Drops the interrupt frame and
; returns to the caller of the primitive. Z is set if the command succeeded.
cmddone leas    12,s
        ldb     FDCCMD          ; also releases INTRQ
        lda     LASTCMD
        bmi     1F
        andb    #$18            ; type I: seek and CRC errors
        bra     2F
1       andb    #$5C            ; types II and III
2       stb     RESULT
        rts

; Spec 6.5: D = pitch table entry B, shifted right by 10 - A places.
pitch   ldx     #PITCHTB
        abx
        abx
        ldx     ,x
        pshs    x               ; the value
        cmpa    #10
        bge     3F
        tsta
        bpl     2F
1       lsr     ,s              ; below octave 0: shift up to octave 0 here
        ror     1,s
        inca
        bne     1B
2       ldx     #shifts         ; skip one shift for each octave
        lsla
        leax    a,x
        puls    d
        jmp     ,x
3       puls    d,pc

shifts  lsra                    ; ten shifts, two bytes each
        rorb
        lsra
        rorb
        lsra
        rorb
        lsra
        rorb
        lsra
        rorb
        lsra
        rorb
        lsra
        rorb
        lsra
        rorb
        lsra
        rorb
        lsra
        rorb
        rts

; Spec 6.5: cutoff A and resonance B for the voice at U, DAC first (spec 3.4).
filter  sta     ,u
        sta     CUTOFF,u
        stb     ,u
        stb     RESON,u
        leau    1,u
        rts

; Spec 6.3. Both do nothing for Y = 0.
copy    leay    ,y
        beq     2F
1       lda     ,x+
        sta     ,u+
        leay    -1,y
        bne     1B
2       rts

exchang leay    ,y
        beq     2F
1       lda     ,x
        ldb     ,u
        sta     ,u+
        stb     ,x+
        leay    -1,y
        bne     1B
2       rts

; ----------------------------------------------------------------- vectors ----

        org     $FFF0
        fdb     reset           ; reserved
        fdb     reset           ; SWI3
        fdb     reset           ; SWI2
        fdb     OSFIRQ
        fdb     OSIRQ
        fdb     reset           ; SWI
        fdb     cmddone         ; NMI
        fdb     reset
