/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Anchor inside this shared object for tg_sym_next. Taking the address of an exported
 * wrapper can resolve to an earlier interposer (the real DJI function), which would make
 * tg_sym_next search after that object and find our own wrapper again. */
#ifndef ANALOG_SYM_ANCHOR_H
#define ANALOG_SYM_ANCHOR_H
static void tg_sym_self_anchor(void) {}
#define TG_SYM_SELF ((const void *)tg_sym_self_anchor)
#endif
