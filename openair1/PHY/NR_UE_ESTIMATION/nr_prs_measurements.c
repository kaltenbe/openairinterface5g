/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr_prs_measurements.h"
#include <limits.h>
#include <math.h>
#include <string.h>
#include "assertions.h"

void nr_ue_rx_clock_read(nr_ue_rx_clock_t *clock, int64_t sample, uint32_t count)
{
  if (!clock->initialized || sample != clock->next_sample)
    clock->generation++;
  clock->initialized = true;
  clock->version++;
  if (__builtin_add_overflow(sample, (int64_t)count, &clock->next_sample))
    clock->initialized = false;
}

void nr_prs_rx_time_add(nr_ue_rx_time_context_t *time, nr_ue_rx_region_t region)
{
  if (region.count && time->num_regions < NR_PRS_RX_REGIONS)
    time->region[time->num_regions++] = region;
}

bool nr_prs_rx_sample(const nr_ue_rx_time_context_t *time, uint32_t offset, uint32_t count, int64_t *sample)
{
  if (!time->generation || !time->sample_rate || !count)
    return false;
  uint64_t pos = offset;
  const uint64_t end = pos + count;
  bool found = false;
  int64_t first = 0;
  while (pos < end) {
    bool covered = false;
    for (unsigned int i = 0; i < time->num_regions; i++) {
      const nr_ue_rx_region_t *r = &time->region[i];
      const uint64_t r_end = (uint64_t)r->buffer_start + r->count;
      if (r->generation != time->generation || pos < r->buffer_start || pos >= r_end)
        continue;
      int64_t current;
      if (__builtin_add_overflow(r->sample, (int64_t)(pos - r->buffer_start), &current))
        return false;
      if (!found) {
        first = current;
        found = true;
      } else {
        int64_t expected;
        if (__builtin_add_overflow(first, (int64_t)(pos - offset), &expected) || current != expected)
          return false;
      }
      pos = r_end < end ? r_end : end;
      covered = true;
      break;
    }
    if (!covered)
      return false;
  }
  *sample = first;
  return true;
}

void nr_prs_build_observation(const NR_DL_FRAME_PARMS *fp,
                              const nr_ue_rx_time_context_t *time,
                              const prs_config_t *config,
                              int trp,
                              int resource,
                              int antenna,
                              int repetition,
                              float toa,
                              bool detected,
                              float snr,
                              double rsrp_dbm,
                              nr_prs_observation_t *o)
{
  *o = (nr_prs_observation_t){.stream_id = time->stream_id,
                              .trp_id = trp,
                              .resource_id = resource,
                              .antenna = antenna,
                              .clock_generation = time->generation,
                              .timing_version = time->version,
                              .association_generation = time->association_generation,
                              .rx_frame = time->frame,
                              .rx_slot = time->slot,
                              .first_symbol = config->SymbolStart,
                              .num_symbols = config->NumPRSSymbols,
                              .repetition = repetition,
                              .period_slots = config->PRSResourceSetPeriod[0],
                              .resource_offset_slots = config->PRSResourceSetPeriod[1] + config->PRSResourceOffset,
                              .repetition_gap = config->PRSResourceTimeGap,
                              .sample_rate = time->sample_rate,
                              .residual_toa = toa,
                              .snr = snr,
                              .rsrp_dbm = rsrp_dbm,
                              .status = NR_PRS_RX_TIME_UNKNOWN};
  if (!detected || !isfinite(toa)) {
    o->status = NR_PRS_NO_DETECTION;
    return;
  }
  if (time->slot < 0 || time->slot >= fp->slots_per_frame || config->NumPRSSymbols <= 0
      || config->SymbolStart + config->NumPRSSymbols > fp->symbols_per_slot)
    return;
  for (int s = config->SymbolStart; s < config->SymbolStart + config->NumPRSSymbols; s++) {
    const uint32_t fft = nr_slot_fep_fft_offset(fp, time->slot, s, true, false);
    int64_t sample;
    if (!nr_prs_rx_sample(time, fft, fp->ofdm_symbol_size, &sample))
      return;
    if (s == config->SymbolStart) {
      // RX phase rotation removes the early FFT offset from the measured delay.
      const int advance = fp->nb_prefix_samples / fp->ofdm_offset_divisor;
      if (__builtin_add_overflow(sample, (int64_t)advance, &o->reference_sample))
        return;
      o->symbol_offset_samples = fft + advance;
    }
  }
  const double integral = floor((double)toa);
  if (integral < INT_MIN || integral > INT_MAX
      || __builtin_add_overflow(o->reference_sample, (int64_t)integral, &o->arrival_sample))
    return;
  o->arrival_fraction = toa - integral;
  o->status = NR_PRS_VALID;
}

static bool add_sample_time(int64_t epoch_ns, int64_t samples, double fraction, uint64_t rate, nr_prs_time_t *time)
{
  if (!rate || rate > INT_MAX)
    return false;
  const int64_t seconds = samples / (int64_t)rate;
  const int64_t remainder = samples % (int64_t)rate;
  int64_t ns;
  if (__builtin_mul_overflow(seconds, INT64_C(1000000000), &ns) || __builtin_add_overflow(epoch_ns, ns, &ns))
    return false;
  const int64_t scaled = remainder * INT64_C(1000000000);
  if (__builtin_add_overflow(ns, scaled / (int64_t)rate, &time->ns))
    return false;
  time->fraction_ns = ((double)(scaled % (int64_t)rate) + fraction * 1e9) / rate;
  const int64_t carry = (int64_t)floor(time->fraction_ns);
  time->fraction_ns -= carry;
  return !__builtin_add_overflow(time->ns, carry, &time->ns);
}

nr_prs_status_t nr_prs_form_pseudorange(const nr_prs_observation_t *o,
                                        const nr_prs_ue_epoch_t *ue,
                                        const nr_prs_tx_epoch_t *tx,
                                        int slots_per_frame,
                                        nr_prs_pseudorange_t *r)
{
  *r = (nr_prs_pseudorange_t){.observation = *o, .pseudorange_m = NAN, .status = o->status};
  if (r->status != NR_PRS_VALID)
    return r->status;
  r->ue_epoch_version = ue->version;
  r->tx_config_version = tx->version;
  r->network_epoch_id = tx->network_epoch_id;
  if (!isfinite(o->residual_toa) || !isfinite(o->arrival_fraction) || o->arrival_fraction < 0 || o->arrival_fraction >= 1)
    return r->status = NR_PRS_RX_TIME_UNKNOWN;
  if (!ue->configured)
    return r->status = NR_PRS_RX_TIME_UNKNOWN;
  if (!tx->configured)
    return r->status = NR_PRS_TX_EPOCH_UNKNOWN;
  if (o->clock_generation != ue->generation || o->clock_generation != tx->clock_generation)
    return r->status = NR_PRS_CLOCK_DISCONTINUITY;
  if (o->trp_id != tx->trp_id || o->association_generation != tx->association_generation || o->rx_frame < tx->first_rx_frame
      || o->rx_frame > tx->last_rx_frame || o->rx_frame > INT64_MAX || tx->rx_frame > INT64_MAX || tx->tx_frame > INT64_MAX
      || slots_per_frame <= 0 || o->period_slots <= 0 || o->rx_slot < 0 || o->rx_slot >= slots_per_frame || o->repetition < 0
      || o->repetition_gap < 0)
    return r->status = NR_PRS_OCCASION_MISMATCH;
  if (!isfinite(tx->max_residual_samples) || tx->max_residual_samples < 0 || fabs(o->residual_toa) > tx->max_residual_samples)
    return r->status = NR_PRS_OUTSIDE_VALIDATED_WINDOW;
  int64_t frame;
  if (__builtin_add_overflow((int64_t)tx->tx_frame, (int64_t)o->rx_frame - (int64_t)tx->rx_frame, &frame) || frame < 0)
    return r->status = NR_PRS_OCCASION_MISMATCH;
  int64_t slot;
  if (__builtin_mul_overflow(frame, (int64_t)slots_per_frame, &slot) || __builtin_add_overflow(slot, (int64_t)o->rx_slot, &slot)
      || __builtin_sub_overflow(slot, (int64_t)o->resource_offset_slots, &slot)
      || __builtin_sub_overflow(slot, (int64_t)o->repetition * o->repetition_gap, &slot) || slot < 0 || slot % o->period_slots)
    return r->status = NR_PRS_OCCASION_MISMATCH;
  r->occurrence = slot / o->period_slots;
  r->tx_frame = frame;
  int64_t frame_ns, tx_ns, samples;
  if (__builtin_mul_overflow(frame - (int64_t)tx->tx_frame, INT64_C(10000000), &frame_ns)
      || __builtin_add_overflow(tx->time_ns, frame_ns, &tx_ns)
      || !add_sample_time(tx_ns, o->symbol_offset_samples, 0, o->sample_rate, &r->tx_time)
      || __builtin_sub_overflow(o->arrival_sample, ue->sample, &samples)
      || !add_sample_time(ue->time_ns, samples, o->arrival_fraction, o->sample_rate, &r->rx_time))
    return r->status = NR_PRS_RX_TIME_UNKNOWN;
  int64_t difference;
  if (__builtin_sub_overflow(r->rx_time.ns, r->tx_time.ns, &difference))
    return r->status = NR_PRS_RX_TIME_UNKNOWN;
  r->pseudorange_m = ((double)difference + r->rx_time.fraction_ns - r->tx_time.fraction_ns) * 0.299792458;
  return r->status = NR_PRS_VALID;
}

void nr_prs_measurements_init(nr_prs_measurements_t *m)
{
  memset(m, 0, sizeof(*m));
  const int rc = pthread_mutex_init(&m->mutex, NULL);
  AssertFatal(rc == 0, "PRS measurement mutex init failed: %d\n", rc);
  m->next_id = 1;
}

void nr_prs_measurements_destroy(nr_prs_measurements_t *m)
{
  const int rc = pthread_mutex_destroy(&m->mutex);
  AssertFatal(rc == 0, "PRS measurement mutex destroy failed: %d\n", rc);
}

void nr_prs_measurements_reset(nr_prs_measurements_t *m)
{
  pthread_mutex_lock(&m->mutex);
  memset(&m->ue_epoch, 0, sizeof(m->ue_epoch));
  memset(m->tx_epoch, 0, sizeof(m->tx_epoch));
  pthread_mutex_unlock(&m->mutex);
}

bool nr_prs_set_ue_epoch(nr_prs_measurements_t *m, const nr_prs_ue_epoch_t *epoch)
{
  if (!epoch->configured || !epoch->generation || !epoch->version)
    return false;
  pthread_mutex_lock(&m->mutex);
  m->ue_epoch = *epoch;
  pthread_mutex_unlock(&m->mutex);
  return true;
}

bool nr_prs_set_tx_epoch(nr_prs_measurements_t *m, const nr_prs_tx_epoch_t *epoch)
{
  if (!epoch->configured || epoch->trp_id >= NR_MAX_PRS_COMB_SIZE || !epoch->version || !epoch->clock_generation
      || !epoch->association_generation || epoch->first_rx_frame > epoch->last_rx_frame || !isfinite(epoch->max_residual_samples)
      || epoch->max_residual_samples < 0)
    return false;
  pthread_mutex_lock(&m->mutex);
  m->tx_epoch[epoch->trp_id] = *epoch;
  pthread_mutex_unlock(&m->mutex);
  return true;
}

void nr_prs_publish(nr_prs_measurements_t *m, const nr_prs_observation_t *o, int slots_per_frame)
{
  if (o->trp_id >= NR_MAX_PRS_COMB_SIZE)
    return;
  pthread_mutex_lock(&m->mutex);
  nr_prs_pseudorange_t *r = &m->history[(m->next_id - 1) % NR_PRS_MEASUREMENT_CAPACITY];
  nr_prs_form_pseudorange(o, &m->ue_epoch, &m->tx_epoch[o->trp_id], slots_per_frame, r);
  r->observation.id = m->next_id++;
  if (m->count == NR_PRS_MEASUREMENT_CAPACITY)
    m->overwritten++;
  else
    m->count++;
  pthread_mutex_unlock(&m->mutex);
}

size_t nr_prs_get_measurements(nr_prs_measurements_t *m,
                               uint64_t after_id,
                               nr_prs_pseudorange_t *records,
                               size_t capacity,
                               uint64_t *overwritten)
{
  pthread_mutex_lock(&m->mutex);
  size_t n = 0;
  for (uint64_t id = m->next_id - m->count; id < m->next_id && n < capacity; id++)
    if (id > after_id)
      records[n++] = m->history[(id - 1) % NR_PRS_MEASUREMENT_CAPACITY];
  if (overwritten)
    *overwritten = m->overwritten;
  pthread_mutex_unlock(&m->mutex);
  return n;
}

const char *nr_prs_status_name(nr_prs_status_t status)
{
  static const char *names[] = {"VALID",
                                "NO_DETECTION",
                                "RX_TIME_UNKNOWN",
                                "TX_EPOCH_UNKNOWN",
                                "OCCASION_MISMATCH",
                                "OUTSIDE_VALIDATED_WINDOW",
                                "CLOCK_DISCONTINUITY"};
  return (unsigned int)status < sizeof(names) / sizeof(*names) ? names[status] : "UNKNOWN";
}
