/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#ifndef NR_PRS_MEASUREMENTS_EXPORT_H
#define NR_PRS_MEASUREMENTS_EXPORT_H

#include "PHY/NR_UE_ESTIMATION/nr_prs_measurements.h"

typedef struct nr_prs_export_s nr_prs_export_t;
nr_prs_export_t *nr_prs_export_start(nr_prs_measurements_t *measurements,
                                     const char *config_path,
                                     const char *output_path,
                                     int ue_id);
void nr_prs_export_stop(nr_prs_export_t *exporter);

#endif
