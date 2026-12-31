; SPDX-License-Identifier: AGPL-3.0-or-later
; A toy OS for the os-builder tests: one 440 Hz sawtooth, no interrupts.
;@ option: CORE_TUNE "Tune" 0..99 = 50
        ORG $8000
        RZB 8                   ; not RMB: asm6809 drops leading reserved space
        JMP irqh
        JMP firqh
        JMP start
        RZB 32                  ; saved settings and the ROM's tick timers
irqh    RTI
firqh   RTI
start   ORCC #$50
        LDS #$BF80
        LDX #0                  ; one cycle of a sawtooth in page 0
        LDA #1
1       STA ,X+
        INCA
        BNE 1B
        LDA #$80                ; a zero byte would halt the oscillator
        STA ,X+
        LDU #$E418              ; open voice 0's filter
        LDD #$C000
        JSR $F5E7
        LDD #1961               ; 440 Hz
        STD pitch
        LDA #$FF
        STA $EC40               ; volume
        CLR $EC80               ; page 0
        CLR $ECC0               ; 256-byte table
        CLR $ECA0               ; free run
main    LDD pitch
        STD outp
        HOOK_TICK
        LDD outp
        STB $EC00
        STA $EC20
        LDY #150
        JSR $F0A7
        INC ticks
        BRA main
