/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "PHY/NR_UE_ESTIMATION/nr_prs_measurements.h"
#include "assertions.h"
#include "common/config/config_userapi.h"
#include "executables/nr-prs-measurements.h"
#include "common/utils/LOG/log.h"
#include <string.h>
#include <unistd.h>

configmodule_interface_t *uniqCfg;
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) AssertFatal(condition, "PRS measurement check failed: %s\n", #condition)

static NR_DL_FRAME_PARMS geometry(int mu, bool threequarter)
{
  const int fft = threequarter ? 1536 : 2048;
  NR_DL_FRAME_PARMS fp = {.numerology_index = mu,
                          .ofdm_symbol_size = fft,
                          .ofdm_offset_divisor = 8,
                          .nb_prefix_samples = fft * 9 / 128,
                          .nb_prefix_samples0 = fft * (9 + (1 << mu)) / 128,
                          .symbols_per_slot = 14,
                          .slots_per_subframe = 1 << mu,
                          .slots_per_frame = 10 << mu};
  fp.samples_per_subframe = fft * 15 * (1 << mu);
  fp.samples_per_frame = 10 * fp.samples_per_subframe;
  fp.samples_per_slotN0 = 14 * (fft + fp.nb_prefix_samples);
  fp.samples_per_slot0 = mu ? fp.samples_per_slotN0 + fp.nb_prefix_samples0 - fp.nb_prefix_samples : fp.samples_per_subframe;
  return fp;
}

static nr_ue_rx_time_context_t context(const NR_DL_FRAME_PARMS *fp, uint64_t frame, int slot, int64_t frame_sample, int shift)
{
  const uint32_t start = get_samples_slot_timestamp(fp, slot);
  const uint32_t first = get_samples_symbol_duration(fp, slot, 0, 1);
  nr_ue_rx_time_context_t time = {.stream_id = 7,
                                  .generation = 1,
                                  .version = 4,
                                  .association_generation = 1,
                                  .frame = frame,
                                  .sample_rate = (uint64_t)fp->samples_per_subframe * 1000,
                                  .slot = slot};
  nr_prs_rx_time_add(&time, (nr_ue_rx_region_t){start, first, frame_sample + start + shift, 1});
  nr_prs_rx_time_add(
      &time,
      (nr_ue_rx_region_t){start + first, get_samples_per_slot(slot, fp) - first, frame_sample + start + first + shift, 1});
  return time;
}

static void test_mapping(void)
{
  nr_ue_rx_clock_t clock = {0};
  nr_ue_rx_clock_read(&clock, 100, 50);
  CHECK(clock.generation == 1 && clock.next_sample == 150);
  nr_ue_rx_clock_read(&clock, 150, 25);
  CHECK(clock.generation == 1);
  nr_ue_rx_clock_read(&clock, 180, 25);
  CHECK(clock.generation == 2);
  nr_ue_rx_clock_read(&clock, 0, 25);
  CHECK(clock.generation == 3);

  for (int mu = 0; mu <= 3; mu++) {
    for (int quarter = 0; quarter < 2; quarter++) {
      NR_DL_FRAME_PARMS fp = geometry(mu, quarter);
      for (int slot = 0; slot < fp.slots_per_frame; slot++) {
        nr_ue_rx_time_context_t time = context(&fp, 1024, slot, INT64_C(9007199254740992), -8);
        prs_config_t config = {.SymbolStart = 0, .NumPRSSymbols = 14, .PRSResourceSetPeriod = {1, 0}};
        nr_prs_observation_t observation;
        nr_prs_build_observation(&fp, &time, &config, 0, 0, 0, 0, -3, true, 10, -70, &observation);
        CHECK(observation.status == NR_PRS_VALID);
        const uint32_t prefix = get_samples_symbol_duration(&fp, slot, 0, 1) - fp.ofdm_symbol_size;
        CHECK(observation.reference_sample == time.region[0].sample + prefix);
        CHECK(observation.arrival_sample == observation.reference_sample - 3);
        time.region[1].sample++;
        CHECK(!nr_prs_rx_sample(&time, time.region[0].buffer_start, get_samples_per_slot(slot, &fp), &observation.arrival_sample));
      }
    }
  }
  NR_DL_FRAME_PARMS fp = geometry(2, false);
  CHECK(nr_slot_fep_fft_offset(&fp, 0, 0, true, false) == 190);
  CHECK(nr_slot_fep_fft_offset(&fp, 1, 0, true, false) == 30878);
  CHECK(nr_slot_fep_fft_offset(&fp, 0, 0, false, false) == 126);
  fp = geometry(0, false);
  CHECK(nr_slot_fep_fft_offset(&fp, 0, 7, true, false) == 15502);

  fp = geometry(1, false);
  nr_ue_rx_time_context_t time = context(&fp, 0, 19, 0, 0);
  prs_config_t config = {.SymbolStart = 13, .NumPRSSymbols = 1};
  nr_prs_observation_t observation;
  time.region[1].count -= 32;
  nr_prs_build_observation(&fp, &time, &config, 0, 0, 0, 0, 0, true, 0, 0, &observation);
  CHECK(observation.status == NR_PRS_RX_TIME_UNKNOWN);
  time.region[1].count += 32;
  time.region[0].generation = 2;
  config.SymbolStart = 0;
  nr_prs_build_observation(&fp, &time, &config, 0, 0, 0, 0, 0, true, 0, 0, &observation);
  CHECK(observation.status == NR_PRS_RX_TIME_UNKNOWN);
  nr_prs_build_observation(&fp, &time, &config, 0, 0, 0, 0, 0, false, 0, 0, &observation);
  CHECK(observation.status == NR_PRS_NO_DETECTION);
}

static nr_prs_observation_t make_observation(uint64_t frame, int slot, int shift, float delay)
{
  const NR_DL_FRAME_PARMS fp = geometry(1, false);
  const int64_t base = INT64_C(9007199254740992);
  nr_ue_rx_time_context_t time = context(&fp, frame, slot, base + frame * fp.samples_per_frame, shift);
  const prs_config_t config = {.SymbolStart = 0, .NumPRSSymbols = 4, .PRSResourceSetPeriod = {1, 0}};
  nr_prs_observation_t o;
  nr_prs_build_observation(&fp, &time, &config, 0, 2, 1, 0, delay - shift, true, 10, -70, &o);
  CHECK(o.status == NR_PRS_VALID);
  return o;
}

static void test_pseudorange(void)
{
  nr_prs_ue_epoch_t ue = {.configured = true,
                          .generation = 1,
                          .version = 1,
                          .sample = INT64_C(9007199254740992),
                          .time_ns = INT64_C(1700000000000000000)};
  nr_prs_tx_epoch_t tx = {.configured = true,
                          .trp_id = 0,
                          .version = 1,
                          .clock_generation = 1,
                          .association_generation = 1,
                          .time_ns = INT64_C(1700000000000000000),
                          .last_rx_frame = 1000000,
                          .max_residual_samples = 100};
  nr_prs_pseudorange_t r;
  for (uint64_t frame = 1023; frame <= 1024; frame++) {
    for (int shift = -8; shift <= 24; shift += 8) {
      nr_prs_observation_t o = make_observation(frame, frame == 1023 ? 19 : 0, shift, 8);
      CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_VALID);
      CHECK(fabs(r.pseudorange_m - 8.0 * 299792458 / 61440000) < 1e-6);
      const double original = r.pseudorange_m;
      ue.time_ns += 1000000000;
      CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_VALID);
      CHECK(fabs(r.pseudorange_m - original - 299792458) < 1e-6);
      ue.time_ns -= 1000000000;
    }
  }
  nr_prs_observation_t o = make_observation(1024, 0, 16, 8.5);
  CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_VALID);
  CHECK(fabs(r.pseudorange_m - 8.5 * 299792458 / 61440000) < 1e-6);
  ue.configured = false;
  CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_RX_TIME_UNKNOWN && isnan(r.pseudorange_m));
  ue.configured = true;
  tx.configured = false;
  CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_TX_EPOCH_UNKNOWN);
  tx.configured = true;
  tx.clock_generation++;
  CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_CLOCK_DISCONTINUITY);
  tx.clock_generation--;
  tx.association_generation++;
  CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_OCCASION_MISMATCH);
  tx.association_generation--;
  tx.max_residual_samples = 1;
  CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_OUTSIDE_VALIDATED_WINDOW);
  tx.max_residual_samples = 100;
  o.period_slots = 20;
  o.resource_offset_slots = 2;
  o.repetition_gap = 2;
  o.repetition = 1;
  o.rx_slot = 3;
  CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_OCCASION_MISMATCH);
  o.rx_slot = 4;
  CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_VALID);
  CHECK(r.occurrence == 1024);
  tx.last_rx_frame = 1023;
  CHECK(nr_prs_form_pseudorange(&o, &ue, &tx, 20, &r) == NR_PRS_OCCASION_MISMATCH);
}

typedef struct {
  nr_prs_measurements_t *measurements;
  atomic_bool done;
} concurrent_test_t;

static void *producer(void *arg)
{
  concurrent_test_t *t = arg;
  for (int i = 0; i < 10000; i++) {
    nr_prs_observation_t o = {.status = NR_PRS_NO_DETECTION, .reference_sample = i, .arrival_sample = i + 8};
    nr_prs_publish(t->measurements, &o, 20);
  }
  atomic_store(&t->done, true);
  return NULL;
}

static void test_history(void)
{
  nr_prs_measurements_t *m = calloc(1, sizeof(*m));
  CHECK(m);
  nr_prs_measurements_init(m);
  concurrent_test_t t = {.measurements = m};
  atomic_init(&t.done, false);
  pthread_t thread;
  CHECK(!pthread_create(&thread, NULL, producer, &t));
  nr_prs_pseudorange_t records[32];
  uint64_t last = 0, overwritten;
  do {
    const size_t n = nr_prs_get_measurements(m, last, records, 32, &overwritten);
    for (size_t i = 0; i < n; i++) {
      const nr_prs_observation_t *o = &records[i].observation;
      CHECK(o->id > last && o->id == o->reference_sample + 1);
      CHECK(o->arrival_sample == o->reference_sample + 8);
      CHECK(records[i].status == NR_PRS_NO_DETECTION && isnan(records[i].pseudorange_m));
      last = o->id;
    }
  } while (!atomic_load(&t.done));
  CHECK(!pthread_join(thread, NULL));
  CHECK(nr_prs_get_measurements(m, UINT64_MAX, records, 32, &overwritten) == 0);
  CHECK(overwritten == 10000 - NR_PRS_MEASUREMENT_CAPACITY);
  nr_prs_measurements_destroy(m);
  free(m);
}

static void test_export(void)
{
  char directory[] = "/tmp/nr-prs-measurements-XXXXXX";
  CHECK(mkdtemp(directory));
  char config_path[128], output_path[128], csv_path[160];
  snprintf(config_path, sizeof(config_path), "%s/epochs", directory);
  snprintf(output_path, sizeof(output_path), "%s/observations", directory);
  snprintf(csv_path, sizeof(csv_path), "%s.ue0.csv", output_path);
  FILE *config = fopen(config_path, "w");
  CHECK(config);
  fprintf(config,
          "ue 1 1 9007199254740992 1700000000000000000\n"
          "trp 0 1 1 1 1 1700000000000000000 0 0 0 1000000 100\n");
  CHECK(!fclose(config));
  nr_prs_measurements_t *m = calloc(1, sizeof(*m));
  CHECK(m);
  nr_prs_measurements_init(m);
  nr_prs_export_t *exporter = nr_prs_export_start(m, config_path, output_path, 0);
  CHECK(exporter);
  nr_prs_observation_t observation = make_observation(1024, 0, 0, 8);
  nr_prs_publish(m, &observation, 20);
  observation.status = NR_PRS_NO_DETECTION;
  nr_prs_publish(m, &observation, 20);
  nr_prs_export_stop(exporter);
  FILE *csv = fopen(csv_path, "r");
  CHECK(csv);
  char line[2048];
  CHECK(fgets(line, sizeof(line), csv) && strstr(line, "observation_id,stream_id"));
  CHECK(fgets(line, sizeof(line), csv) && strstr(line, ",VALID,"));
  CHECK(fgets(line, sizeof(line), csv) && strstr(line, ",,NO_DETECTION,"));
  CHECK(!fgets(line, sizeof(line), csv));
  CHECK(!fclose(csv));
  nr_prs_measurements_reset(m);
  CHECK(!m->ue_epoch.configured && !m->tx_epoch[0].configured && m->count == 2);
  nr_prs_measurements_destroy(m);
  free(m);
  CHECK(!unlink(csv_path) && !unlink(config_path) && !rmdir(directory));
}

int main(void)
{
  logInit();
  test_mapping();
  test_pseudorange();
  test_history();
  test_export();
  logTerm();
  puts("PRS timestamp, epoch, pseudorange and concurrent-history checks completed");
  return 0;
}
