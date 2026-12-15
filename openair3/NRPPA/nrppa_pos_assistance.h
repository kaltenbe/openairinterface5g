/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */
#ifndef NRPPA_POS_ASSISTANCE_H
#define NRPPA_POS_ASSISTANCE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct NRPPA_Assistance_Information;

/* The encoded buffer is owned by the caller; failure clears valid outputs. */
bool nrppa_serialize_pos_assistance(const struct NRPPA_Assistance_Information *info, uint8_t **encoded, size_t *encoded_len);

enum { NRPPA_POS_SIB_6_1, NRPPA_POS_SIB_6_2, NRPPA_POS_SIB_COUNT };

typedef struct {
  uint8_t *data;
  size_t len;
} nrppa_pos_sib_segment_t;

typedef struct {
  uint32_t period_frames;
  nrppa_pos_sib_segment_t sib[NRPPA_POS_SIB_COUNT];
} nrppa_pos_si_t;

typedef struct {
  int count;
  nrppa_pos_si_t si[NRPPA_POS_SIB_COUNT];
} nrppa_pos_assistance_t;

/* TS 38.455 sections 9.2.19 and 9.2.20: preserve SI grouping and periodicities.
 * Each supported PosSIB has one segment and occurs at most once in the update. */
bool nrppa_decode_pos_assistance(const uint8_t *encoded, size_t encoded_len, nrppa_pos_assistance_t *out);
void nrppa_free_pos_assistance(nrppa_pos_assistance_t *assistance);

#endif
