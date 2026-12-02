/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_PRS_PSEUDORANGE_H
#define NR_PRS_PSEUDORANGE_H

#include "PHY/defs_nr_common.h"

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

typedef struct {
  bool configured;
  uint64_t frame;
  int64_t tx_time_ns;
  int64_t rx_sample;
  int64_t rx_time_ns;
} nr_prs_epoch_t;

double nr_prs_pseudorange(const NR_DL_FRAME_PARMS *fp,
                          const nr_prs_rx_samples_t *rx,
                          const nr_prs_epoch_t *epoch,
                          int first_symbol,
                          int num_symbols,
                          float toa);

#endif
