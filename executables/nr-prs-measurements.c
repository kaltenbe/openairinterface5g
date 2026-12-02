/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "nr-prs-measurements.h"
#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdatomic.h>
#include <string.h>
#include <time.h>
#include "common/utils/LOG/log.h"

struct nr_prs_export_s {
  nr_prs_measurements_t *measurements;
  FILE *file;
  pthread_t thread;
  atomic_bool stop;
};

static bool read_epochs(nr_prs_measurements_t *m, const char *path)
{
  FILE *file = fopen(path, "r");
  if (!file) {
    LOG_E(NR_PHY, "Cannot open PRS epoch configuration %s: %s\n", path, strerror(errno));
    return false;
  }
  char line[512];
  bool valid = true;
  int line_number = 0;
  while (fgets(line, sizeof(line), file)) {
    line_number++;
    char kind[8], extra;
    if (sscanf(line, "%7s", kind) != 1 || kind[0] == '#')
      continue;
    if (!strcmp(kind, "ue")) {
      nr_prs_ue_epoch_t epoch = {.configured = true};
      const int n = sscanf(line,
                           "%*s %" SCNu64 " %" SCNu64 " %" SCNd64 " %" SCNd64 " %c",
                           &epoch.generation,
                           &epoch.version,
                           &epoch.sample,
                           &epoch.time_ns,
                           &extra);
      valid = n == 4 && nr_prs_set_ue_epoch(m, &epoch);
    } else if (!strcmp(kind, "trp")) {
      nr_prs_tx_epoch_t epoch = {.configured = true};
      const int n = sscanf(line,
                           "%*s %" SCNu32 " %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNu64 " %" SCNd64 " %" SCNu64 " %" SCNu64
                           " %" SCNu64 " %" SCNu64 " %lf %c",
                           &epoch.trp_id,
                           &epoch.network_epoch_id,
                           &epoch.version,
                           &epoch.clock_generation,
                           &epoch.association_generation,
                           &epoch.time_ns,
                           &epoch.tx_frame,
                           &epoch.rx_frame,
                           &epoch.first_rx_frame,
                           &epoch.last_rx_frame,
                           &epoch.max_residual_samples,
                           &extra);
      valid = n == 11 && nr_prs_set_tx_epoch(m, &epoch);
    } else {
      valid = false;
    }
    if (!valid) {
      LOG_E(NR_PHY, "Invalid PRS epoch configuration %s:%d\n", path, line_number);
      break;
    }
  }
  valid = valid && !ferror(file);
  fclose(file);
  if (!valid)
    nr_prs_measurements_reset(m);
  return valid;
}

static void write_record(FILE *file, const nr_prs_pseudorange_t *r, uint64_t overwritten)
{
  const nr_prs_observation_t *o = &r->observation;
  fprintf(file,
          "%" PRIu64 ",%u,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%u,%u,%u,%" PRIu64
          ",%d,%d,%d,%d,%" PRIu64 ",%" PRIu64 ",%" PRIu64 ",%" PRId64 ",%" PRId64 ",%.9g,%.9g,%" PRId64 ",%.9g,%" PRId64 ",%.9g,",
          o->id,
          o->stream_id,
          o->clock_generation,
          o->timing_version,
          o->association_generation,
          r->network_epoch_id,
          r->ue_epoch_version,
          r->tx_config_version,
          o->trp_id,
          o->resource_id,
          o->antenna,
          o->rx_frame,
          o->rx_slot,
          o->first_symbol,
          o->num_symbols,
          o->repetition,
          r->tx_frame,
          r->occurrence,
          o->sample_rate,
          o->reference_sample,
          o->arrival_sample,
          o->arrival_fraction,
          o->residual_toa,
          r->tx_time.ns,
          r->tx_time.fraction_ns,
          r->rx_time.ns,
          r->rx_time.fraction_ns);
  if (r->status == NR_PRS_VALID)
    fprintf(file, "%.17g", r->pseudorange_m);
  fprintf(file, ",%s,%.9g,%.9g,%" PRIu64 "\n", nr_prs_status_name(r->status), o->snr, o->rsrp_dbm, overwritten);
}

static void *export_records(void *arg)
{
  nr_prs_export_t *exporter = arg;
  uint64_t last = 0;
  nr_prs_pseudorange_t records[32];
  for (;;) {
    const bool stop = atomic_load_explicit(&exporter->stop, memory_order_acquire);
    uint64_t overwritten;
    const size_t n = nr_prs_get_measurements(exporter->measurements, last, records, 32, &overwritten);
    for (size_t i = 0; i < n; i++) {
      write_record(exporter->file, &records[i], overwritten);
      last = records[i].observation.id;
    }
    if (ferror(exporter->file)) {
      LOG_E(NR_PHY, "PRS measurement export failed: %s\n", strerror(errno));
      break;
    }
    if (n == 32)
      continue;
    if (fflush(exporter->file)) {
      LOG_E(NR_PHY, "PRS measurement export flush failed: %s\n", strerror(errno));
      break;
    }
    if (stop)
      break;
    const struct timespec delay = {.tv_nsec = 10000000};
    nanosleep(&delay, NULL);
  }
  return NULL;
}

nr_prs_export_t *nr_prs_export_start(nr_prs_measurements_t *m, const char *config_path, const char *output_path, int ue_id)
{
  if (config_path && !read_epochs(m, config_path))
    return NULL;
  if (!output_path)
    return NULL;
  nr_prs_export_t *exporter = calloc(1, sizeof(*exporter));
  if (!exporter)
    return NULL;
  char path[4096];
  const int len = snprintf(path, sizeof(path), "%s.ue%d.csv", output_path, ue_id);
  if (len < 0 || len >= sizeof(path)) {
    free(exporter);
    return NULL;
  }
  exporter->file = fopen(path, "wx");
  if (!exporter->file) {
    LOG_E(NR_PHY, "Cannot create PRS measurement export %s: %s\n", path, strerror(errno));
    free(exporter);
    return NULL;
  }
  fprintf(exporter->file,
          "observation_id,stream_id,clock_generation,timing_version,association_generation,network_epoch_id,"
          "ue_epoch_version,tx_config_version,trp_id,resource_id,antenna,rx_frame,rx_slot,first_symbol,num_symbols,"
          "repetition,tx_frame,occurrence,sample_rate,reference_sample,arrival_sample,arrival_fraction,residual_toa,"
          "tx_ns,tx_fraction_ns,rx_ns,rx_fraction_ns,pseudorange_m,status,snr,rsrp_dbm,overwritten\n");
  exporter->measurements = m;
  atomic_init(&exporter->stop, false);
  const int rc = pthread_create(&exporter->thread, NULL, export_records, exporter);
  if (rc) {
    LOG_E(NR_PHY, "Cannot start PRS exporter: %s\n", strerror(rc));
    fclose(exporter->file);
    free(exporter);
    return NULL;
  }
  LOG_I(NR_PHY, "PRS measurement export: %s\n", path);
  return exporter;
}

void nr_prs_export_stop(nr_prs_export_t *exporter)
{
  if (!exporter)
    return;
  atomic_store_explicit(&exporter->stop, true, memory_order_release);
  pthread_join(exporter->thread, NULL);
  fclose(exporter->file);
  free(exporter);
}
