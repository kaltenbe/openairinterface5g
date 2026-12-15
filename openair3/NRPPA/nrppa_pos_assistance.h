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

/* TS 38.455 sections 9.2.19 and 9.2.20: one unsegmented PosSIB for F1 delivery.
 * The decoded segment is independently allocated and owned by the caller. With valid
 * output pointers, failure resets buffers to NULL and lengths/period to zero. */
bool nrppa_decode_pos_assistance(const uint8_t *encoded, size_t encoded_len, uint8_t **segment,
                                 size_t *segment_len, uint32_t *period_frames);

#endif
