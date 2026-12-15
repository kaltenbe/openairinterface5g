/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#ifndef RRC_POSSIB_H
#define RRC_POSSIB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct NR_BCCH_DL_SCH_Message;
struct NR_SIB1;

/* The caller owns the returned message; the input bytes are copied. */
struct NR_BCCH_DL_SCH_Message *create_rrc_possib_from_segment(const uint8_t *segment, size_t length);

bool nr_rrc_possib_periodicity_supported(uint32_t frames);
/* TS 38.331 section 6.2.2: replace only PosSI scheduling, retaining ordinary SI
 * and unrelated extensions. Invalid input leaves SIB1 unchanged. The caller
 * owns SIB1 and serializes mutation with its encoding and broadcast activation. */
bool nr_rrc_set_possib_schedule(struct NR_SIB1 *sib1, uint32_t frames);
/* Idempotent; retains the extension containing unrelated optional fields. */
void nr_rrc_remove_possib_schedule(struct NR_SIB1 *sib1);

#endif
