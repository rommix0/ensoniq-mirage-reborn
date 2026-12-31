; SPDX-License-Identifier: AGPL-3.0-or-later
;@ name: Trill
;@ about: Alternates between two notes.
;@ hook: TICK trl_tick
trl_tick LDA ticks
        BITA #$20
        BEQ 1F
        RTS
1       LDD outp
        LSRA
        RORB
        LSRA
        RORB
        ADDD outp
        STD outp
        RTS
