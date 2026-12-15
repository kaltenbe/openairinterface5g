/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#ifndef RRC_POSSIB_H
#define RRC_POSSIB_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "common/utils/nr/nr_common.h"

struct NR_BCCH_DL_SCH_Message;
struct NR_SIB1;

enum { NR_POS_SIB_6_1 = 1, NR_POS_SIB_6_2 = 2 };

typedef struct {
  const uint8_t *data;
  size_t len;
} nr_rrc_pos_sib_segment_t;

typedef struct {
  unsigned types;
  uint32_t period_frames;
} nr_rrc_pos_si_schedule_t;

/* The caller owns the returned message; the input bytes are copied. */
struct NR_BCCH_DL_SCH_Message *create_rrc_pos_si(const nr_rrc_pos_sib_segment_t *prs, const nr_rrc_pos_sib_segment_t *location);

bool nr_rrc_possib_periodicity_supported(uint32_t frames);
/* TS 38.331 section 6.2.2: replace only PosSI scheduling, retaining ordinary SI
 * and unrelated extensions. Invalid input leaves SIB1 unchanged. The caller
 * owns SIB1 and serializes mutation with its encoding and broadcast activation. */
bool nr_rrc_set_possib_schedule(struct NR_SIB1 *sib1, int count, const nr_rrc_pos_si_schedule_t schedule[count]);
/* Idempotent; retains the extension containing unrelated optional fields. */
void nr_rrc_remove_possib_schedule(struct NR_SIB1 *sib1);

#endif
