/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_prs_pseudorange.h"
#include <limits.h>
#include <math.h>

double nr_prs_pseudorange(const NR_DL_FRAME_PARMS *fp,
                          const nr_prs_rx_samples_t *rx,
                          const nr_prs_epoch_t *epoch,
                          int first_symbol,
                          int num_symbols,
                          float toa)
{
  if (!epoch->configured || !isfinite(toa) || !fp->samples_per_subframe || !fp->ofdm_offset_divisor || rx->frame > INT64_MAX
      || epoch->frame > INT64_MAX || rx->slot < 0 || rx->slot >= fp->slots_per_frame || first_symbol < 0 || num_symbols <= 0
      || num_symbols > fp->symbols_per_slot || first_symbol > fp->symbols_per_slot - num_symbols)
    return NAN;

  int64_t frame_sample = 0;
  bool anchored = false;
  for (int i = 0; i < 2; i++) {
    const nr_prs_sample_region_t *r = &rx->region[i];
    if (!r->count)
      continue;
    int64_t origin;
    if (__builtin_sub_overflow(r->sample, (int64_t)r->offset, &origin) || (anchored && origin != frame_sample))
      return NAN;
    frame_sample = origin;
    anchored = true;
  }
  if (!anchored)
    return NAN;

  for (int s = first_symbol; s < first_symbol + num_symbols; s++) {
    uint64_t pos = nr_slot_fep_fft_offset(fp, rx->slot, s, true, false);
    const uint64_t end = pos + fp->ofdm_symbol_size;
    while (pos < end) {
      uint64_t covered = pos;
      for (int i = 0; i < 2; i++) {
        const nr_prs_sample_region_t *r = &rx->region[i];
        if (pos >= r->offset && pos < (uint64_t)r->offset + r->count)
          covered = (uint64_t)r->offset + r->count;
      }
      if (covered == pos)
        return NAN;
      pos = covered;
    }
  }

  // The compensated useful-symbol reference occurs in both RX and TX time and cancels.
  int64_t samples, frame_ns, delta_ns;
  if (__builtin_sub_overflow(frame_sample, epoch->rx_sample, &samples)
      || __builtin_mul_overflow((int64_t)rx->frame - (int64_t)epoch->frame, INT64_C(10000000), &frame_ns)
      || __builtin_sub_overflow(epoch->rx_time_ns, epoch->tx_time_ns, &delta_ns)
      || __builtin_sub_overflow(delta_ns, frame_ns, &delta_ns))
    return NAN;
  return 299792458.0 * (delta_ns * 1e-9 + ((double)samples + toa) / ((double)fp->samples_per_subframe * 1000));
}
