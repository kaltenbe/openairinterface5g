/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_PRS_MEASUREMENTS_H
#define NR_PRS_MEASUREMENTS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <pthread.h>
#include "PHY/defs_nr_common.h"

#define NR_PRS_MEASUREMENT_CAPACITY 256
#define NR_PRS_RX_REGIONS 2

typedef enum {
  NR_PRS_VALID,
  NR_PRS_NO_DETECTION,
  NR_PRS_RX_TIME_UNKNOWN,
  NR_PRS_TX_EPOCH_UNKNOWN,
  NR_PRS_OCCASION_MISMATCH,
  NR_PRS_OUTSIDE_VALIDATED_WINDOW,
  NR_PRS_CLOCK_DISCONTINUITY,
} nr_prs_status_t;

typedef struct {
  uint64_t generation;
  uint64_t version;
  int64_t next_sample;
  bool initialized;
} nr_ue_rx_clock_t;

typedef struct {
  uint32_t buffer_start;
  uint32_t count;
  int64_t sample;
  uint64_t generation;
} nr_ue_rx_region_t;

typedef struct {
  uint32_t stream_id;
  uint64_t generation;
  uint64_t version;
  uint64_t association_generation;
  uint64_t frame;
  uint64_t sample_rate;
  int slot;
  unsigned int num_regions;
  nr_ue_rx_region_t region[NR_PRS_RX_REGIONS];
} nr_ue_rx_time_context_t;

typedef struct {
  int64_t ns;
  double fraction_ns;
} nr_prs_time_t;

typedef struct {
  bool configured;
  uint64_t generation;
  uint64_t version;
  int64_t sample;
  int64_t time_ns;
} nr_prs_ue_epoch_t;

typedef struct {
  bool configured;
  uint32_t trp_id;
  uint64_t network_epoch_id;
  uint64_t version;
  uint64_t clock_generation;
  uint64_t association_generation;
  int64_t time_ns;
  uint64_t tx_frame;
  uint64_t rx_frame;
  uint64_t first_rx_frame;
  uint64_t last_rx_frame;
  double max_residual_samples;
} nr_prs_tx_epoch_t;

typedef struct {
  uint64_t id;
  uint32_t stream_id;
  uint32_t trp_id;
  uint16_t resource_id;
  uint16_t antenna;
  uint64_t clock_generation;
  uint64_t timing_version;
  uint64_t association_generation;
  uint64_t rx_frame;
  int rx_slot;
  int first_symbol;
  int num_symbols;
  int repetition;
  int period_slots;
  int resource_offset_slots;
  int repetition_gap;
  uint64_t sample_rate;
  int64_t reference_sample;
  int64_t arrival_sample;
  double arrival_fraction;
  float residual_toa;
  float snr;
  double rsrp_dbm;
  int64_t symbol_offset_samples;
  nr_prs_status_t status;
} nr_prs_observation_t;

typedef struct {
  nr_prs_observation_t observation;
  uint64_t network_epoch_id;
  uint64_t tx_config_version;
  uint64_t ue_epoch_version;
  uint64_t tx_frame;
  uint64_t occurrence;
  nr_prs_time_t rx_time;
  nr_prs_time_t tx_time;
  double pseudorange_m;
  nr_prs_status_t status;
} nr_prs_pseudorange_t;

typedef struct {
  pthread_mutex_t mutex;
  nr_prs_ue_epoch_t ue_epoch;
  nr_prs_tx_epoch_t tx_epoch[NR_MAX_PRS_COMB_SIZE];
  nr_prs_pseudorange_t history[NR_PRS_MEASUREMENT_CAPACITY];
  uint64_t next_id;
  uint64_t overwritten;
  size_t count;
} nr_prs_measurements_t;

void nr_ue_rx_clock_read(nr_ue_rx_clock_t *clock, int64_t sample, uint32_t count);
void nr_prs_rx_time_add(nr_ue_rx_time_context_t *time, nr_ue_rx_region_t region);
bool nr_prs_rx_sample(const nr_ue_rx_time_context_t *time, uint32_t offset, uint32_t count, int64_t *sample);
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
                              nr_prs_observation_t *observation);
nr_prs_status_t nr_prs_form_pseudorange(const nr_prs_observation_t *observation,
                                        const nr_prs_ue_epoch_t *ue_epoch,
                                        const nr_prs_tx_epoch_t *tx_epoch,
                                        int slots_per_frame,
                                        nr_prs_pseudorange_t *result);
void nr_prs_measurements_init(nr_prs_measurements_t *measurements);
void nr_prs_measurements_destroy(nr_prs_measurements_t *measurements);
void nr_prs_measurements_reset(nr_prs_measurements_t *measurements);
bool nr_prs_set_ue_epoch(nr_prs_measurements_t *measurements, const nr_prs_ue_epoch_t *epoch);
bool nr_prs_set_tx_epoch(nr_prs_measurements_t *measurements, const nr_prs_tx_epoch_t *epoch);
void nr_prs_publish(nr_prs_measurements_t *measurements, const nr_prs_observation_t *observation, int slots_per_frame);
size_t nr_prs_get_measurements(nr_prs_measurements_t *measurements,
                               uint64_t after_id,
                               nr_prs_pseudorange_t *records,
                               size_t capacity,
                               uint64_t *overwritten);
const char *nr_prs_status_name(nr_prs_status_t status);

#endif
