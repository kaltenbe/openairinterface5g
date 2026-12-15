/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#include "../rrc_gNB_NRPPA.h"
#include "../rrc_cell_management.h"
#include "openair2/F1AP/lib/f1ap_positioning.h"
#include <assert.h>
#include <string.h>

static int compare_du(nr_rrc_du_container_t *a, nr_rrc_du_container_t *b)
{
  return (a->assoc_id > b->assoc_id) - (a->assoc_id < b->assoc_id);
}
RB_GENERATE(rrc_du_tree, nr_rrc_du_container_t, entries, compare_du);

static f1ap_pos_assistance_control_t sent[4];
static sctp_assoc_t associations[4];
static int count;
static void record(sctp_assoc_t assoc, const f1ap_pos_assistance_control_t *message)
{
  assert(count < 4);
  associations[count] = assoc;
  sent[count++] = cp_pos_assistance_control(message);
}
static void clear(void)
{
  for (int i = 0; i < count; i++)
    free_pos_assistance_control(&sent[i]);
  count = 0;
}
int main(void)
{
  logInit();
  gNB_RRC_INST *rrc = calloc_or_fail(1, sizeof(*rrc));
  RB_INIT(&rrc->dus);
  rrc->mac_rrc.pos_assistance_control = record;
  nr_rrc_du_container_t du1 = {.assoc_id = 1}, du2 = {.assoc_id = 2};
  nr_rrc_cell_container_t cell1 = {.info = {.cell_id = 1, .plmn = {.mcc = 208, .mnc = 95, .mnc_digit_length = 2}}};
  nr_rrc_cell_container_t cell2 = {.info = {.cell_id = 2, .plmn = {.mcc = 208, .mnc = 95, .mnc_digit_length = 2}}};
  nr_rrc_cell_container_t *p1 = &cell1, *p2 = &cell2;
  seq_arr_init(&du1.cells, sizeof(p1));
  seq_arr_init(&du2.cells, sizeof(p2));
  seq_arr_push_back(&du1.cells, &p1, sizeof(p1));
  seq_arr_push_back(&du2.cells, &p2, sizeof(p2));
  assert(!RB_INSERT(rrc_du_tree, &rrc->dus, &du1));
  assert(!RB_INSERT(rrc_du_tree, &rrc->dus, &du2));
  uint8_t bytes[] = {7, 8};
  nrppa_assistance_control_t control = {.transaction_id = 300, .start = true, .assistance = bytes, .assistance_len = 2};
  rrc_gNB_process_assistance_control(rrc, &control);
  assert(count == 2 && associations[0] == 1 && associations[1] == 2);
  assert(sent[0].transaction_id != sent[1].transaction_id && sent[0].assistance != bytes);
  clear();
  nrppa_assistance_cell_t cells[] = {{{0x02, 0xf8, 0x59}, 2}, {{0x02, 0xf8, 0x59}, 2}};
  control.cells_present = true;
  control.cells = cells;
  control.cell_count = 2;
  rrc_gNB_process_assistance_control(rrc, &control);
  assert(count == 1 && associations[0] == 2 && sent[0].cell.nr_cellid == 2);
  clear();
  cells[1].nr_cell_id = 3;
  rrc_gNB_process_assistance_control(rrc, &control);
  assert(count == 0);
  seq_arr_free(&du1.cells, NULL);
  seq_arr_free(&du2.cells, NULL);
  free(rrc);
  logTerm();
  return 0;
}
