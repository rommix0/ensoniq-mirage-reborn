; SPDX-License-Identifier: AGPL-3.0-or-later
;@ name: Octave up
;@ about: Plays higher.
;@ option: OCT_SHIFT "Octaves" 0..2 = 1
;@ hook: TICK oct_tick
oct_tick LDB #OCT_SHIFT
        BEQ 2F
1       ASL outp+1
        ROL outp
        DECB
        BNE 1B
2       RTS
