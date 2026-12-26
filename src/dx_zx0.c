// Adapted from zx0_6502.asm. Copyright John Brandwood 2021.
// Boost Software License 1.0, https://www.boost.org/LICENSE_1_0.txt
// This Oscar64 port renames the zero-page operands, expands ZX0_FROM_BANK=0,
// encodes the minimum match length as $fe and patches zx0_lz_page+1/+2.
#include "dx_zx0.h"

__zeropage volatile unsigned dx_zx0_src, dx_zx0_dst, dx_zx0_len, dx_zx0_off;
__asm dx_zx0_raw {
	ldy #$ff
	sty dx_zx0_off
	sty dx_zx0_off+1
	iny
	sty dx_zx0_len+1
	ldx #$40
zx0_next_cmd:
	lda #1
	sta dx_zx0_len
	txa
	asl
	bcc zx0_cp_literal
zx0_new_offset:
	jsr zx0_gamma_flag
	tya
	sbc dx_zx0_len
	bcs zx0_got_eof
	sec
	ror
	sta dx_zx0_off+1
	lda (dx_zx0_src),y
	inc dx_zx0_src
	beq zx0_inc_of_src
zx0_off_skip1:
	ror
	sta dx_zx0_off
	lda #$fe
	bcs zx0_get_lz_dst
	lda #1
	sta dx_zx0_len
	txa
	jsr zx0_gamma_data
	lda dx_zx0_len
	eor #$ff
zx0_get_lz_dst:
	tay
	eor #$ff
	adc dx_zx0_dst
	sta dx_zx0_dst
	bcs zx0_get_lz_win
	dec dx_zx0_dst+1
zx0_get_lz_win:
	clc
	adc dx_zx0_off
	sta zx0_lz_page+1
	lda dx_zx0_dst+1
	adc dx_zx0_off+1
	sta zx0_lz_page+2
zx0_lz_page:
	lda $1234,y
	sta (dx_zx0_dst),y
	iny
	bne zx0_lz_page
	inc dx_zx0_dst+1
	lda dx_zx0_len+1
	beq zx0_next_cmd
	dec dx_zx0_len+1
	inc zx0_lz_page+2
	bne zx0_lz_page
zx0_got_eof:
	rts
zx0_cp_literal:
	jsr zx0_gamma_flag
	pha
	ldx dx_zx0_len
	bne zx0_cp_byte
zx0_cp_page:
	dec dx_zx0_len+1
zx0_cp_byte:
	lda (dx_zx0_src),y
	sta (dx_zx0_dst),y
	inc dx_zx0_src
	beq zx0_inc_cp_src
zx0_cp_skip1:
	inc dx_zx0_dst
	beq zx0_inc_cp_dst
zx0_cp_skip2:
	dex
	bne zx0_cp_byte
	lda dx_zx0_len+1
	bne zx0_cp_page
	inx
	stx dx_zx0_len
	pla
	asl
	bcs zx0_new_offset
	jsr zx0_gamma_flag
	tya
	sbc dx_zx0_len
	sec
	bne zx0_get_lz_dst
	dec dx_zx0_len+1
	bcs zx0_get_lz_dst
zx0_inc_of_src:
	inc dx_zx0_src+1
	bne zx0_off_skip1
zx0_inc_cp_src:
	inc dx_zx0_src+1
	bcs zx0_cp_skip1
zx0_inc_cp_dst:
	inc dx_zx0_dst+1
	bcs zx0_cp_skip2
zx0_inc_ga_src:
	inc dx_zx0_src+1
	bne zx0_gamma_skip
zx0_gamma_data:
	asl
	rol dx_zx0_len
zx0_gamma_flag:
	asl
	bcc zx0_gamma_data
	bne zx0_gamma_done
zx0_gamma_load:
	lda (dx_zx0_src),y
	inc dx_zx0_src
	beq zx0_inc_ga_src
zx0_gamma_skip:
	rol
	bcs zx0_gamma_done
zx0_gamma_word:
	asl
	rol dx_zx0_len
	rol dx_zx0_len+1
	asl
	bcc zx0_gamma_word
	beq zx0_gamma_load
zx0_gamma_done:
	tax
	rts
}
void dx_zx0_unpack(const unsigned char *src, volatile unsigned char *dst)
{
	dx_zx0_src = (unsigned)src;
	dx_zx0_dst = (unsigned)dst;
	__asm volatile {
		jsr dx_zx0_raw
	}
}
