/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_PRS_PSEUDORANGE_H
#define NR_PRS_PSEUDORANGE_H

#include "PHY/defs_nr_common.h"
#include "nr_prs_rx_samples.h"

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
