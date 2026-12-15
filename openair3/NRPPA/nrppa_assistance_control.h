/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#ifndef NRPPA_ASSISTANCE_CONTROL_H
#define NRPPA_ASSISTANCE_CONTROL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct NRPPA_NRPPA_PDU;
typedef struct {
  uint8_t plmn[3];
  uint64_t nr_cell_id;
} nrppa_assistance_cell_t;

typedef struct {
  uint16_t transaction_id;
  bool start;
  bool cells_present;
  size_t cell_count;
  nrppa_assistance_cell_t *cells;
  size_t assistance_len;
  uint8_t *assistance;
} nrppa_assistance_control_t;

/* The result owns its allocations. On failure it is reset to zero. */
bool nrppa_parse_assistance_control(const struct NRPPA_NRPPA_PDU *pdu, nrppa_assistance_control_t *out);
bool nrppa_copy_assistance_control(const nrppa_assistance_control_t *source, nrppa_assistance_control_t *out);
void nrppa_free_assistance_control(nrppa_assistance_control_t *control);
#endif
