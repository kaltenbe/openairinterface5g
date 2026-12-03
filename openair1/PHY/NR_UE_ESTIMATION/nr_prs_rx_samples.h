/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_PRS_RX_SAMPLES_H
#define NR_PRS_RX_SAMPLES_H

#include <stdint.h>

typedef struct {
  uint32_t offset;
  uint32_t count;
  int64_t sample;
} nr_prs_sample_region_t;

typedef struct {
  uint64_t frame;
  int slot;
  nr_prs_sample_region_t region[2];
} nr_prs_rx_samples_t;

#endif
