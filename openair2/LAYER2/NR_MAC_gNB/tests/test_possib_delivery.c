/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#include "common/ran_context.h"
#include "LAYER2/NR_MAC_gNB/nr_mac_gNB.h"
#include "LAYER2/NR_MAC_gNB/mac_rrc_dl_handler.h"
#include "openair2/RRC/NR/nr_rrc_defs.h"
#include "F1AP_F1AP-PDU.h"
#include "openair2/F1AP/f1ap_du_positioning.h"
#include "openair2/F1AP/lib/f1ap_positioning.h"
#include "openair3/NRPPA/nrppa_pos_assistance.h"
#include "NRPPA_Assistance-Information.h"
#include <assert.h>
#include "aper_decoder.h"
#include "aper_encoder.h"

/* Build an LMF-like value solely for codec tests. */
static bool fixture(const uint8_t *payload, size_t length, uint32_t period, uint8_t **wire, size_t *wire_len)
{
  if (!wire || !wire_len)
    return false;
  *wire = NULL;
  *wire_len = 0;
  if (!payload || !length || period < 8 || period > 512 || (period & (period - 1)))
    return false;
  NRPPA_Assistance_Information_t info = {0};
  SystemInformation__Member *system = calloc(1, sizeof(*system));
  PosSIBs__Member *sib = calloc(1, sizeof(*sib));
  PosSIB_Segments__Member *part = calloc(1, sizeof(*part));
  assert(system && sib && part);
  while (period > 8) {
    system->broadcastPeriodicity++;
    period /= 2;
  }
  sib->posSIB_Type = NRPPA_PosSIB_Type_posSibType6_1;
  assert(asn_sequence_add(&info.systemInformation.list, system) == 0);
  assert(asn_sequence_add(&system->posSIBs.list, sib) == 0);
  assert(asn_sequence_add(&sib->posSIB_Segments.list, part) == 0);
  assert(OCTET_STRING_fromBuf(&part->assistanceDataSIBelement, (const char *)payload, length) == 0);
  bool ok = nrppa_serialize_pos_assistance(&info, wire, wire_len);
  ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_NRPPA_Assistance_Information, &info);
  return ok;
}

static void deliver_f1(const f1ap_pos_assistance_control_t *control)
{
  F1AP_F1AP_PDU_t *pdu = encode_pos_assistance_control(control);
  DevAssert(pdu);
  void *wire = NULL;
  ssize_t length = aper_encode_to_new_buffer(&asn_DEF_F1AP_F1AP_PDU, NULL, pdu, &wire);
  DevAssert(length > 0);
  ASN_STRUCT_FREE(asn_DEF_F1AP_F1AP_PDU, pdu);
  pdu = NULL;
  asn_dec_rval_t dec = aper_decode_complete(NULL, &asn_DEF_F1AP_F1AP_PDU, (void **)&pdu, wire, length);
  DevAssert(dec.code == RC_OK);
  free(wire);
  DevAssert(DU_handle_POS_ASSISTANCE_CONTROL(0, 42, 0, pdu) == 0);
  ASN_STRUCT_FREE(asn_DEF_F1AP_F1AP_PDU, pdu);
}

void test_possib_delivery(void)
{
  gNB_MAC_INST *mac = calloc_or_fail(1, sizeof(*mac));
  seq_arr_init(&mac->cells, sizeof(nr_cell_sched_t));
  nr_cell_sched_t *cell = calloc_or_fail(1, sizeof(*cell));
  cell->nr_cellid = 123;
  cell->plmn = (plmn_id_t){.mcc = 208, .mnc = 95, .mnc_digit_length = 2};
  seq_arr_push_back(&mac->cells, cell, sizeof(*cell));
  free(cell);
  cell = seq_arr_at(&mac->cells, 0);
  DevAssert(pthread_mutex_init(&mac->sched_lock, NULL) == 0);
  gNB_MAC_INST **saved = RC.nrmac;
  gNB_MAC_INST *instances[] = {mac};
  RC.nrmac = instances;
  nr_mac_rrc_dl_if_t direct = {0};
  mac_rrc_dl_direct_init(&direct);
  const uint8_t bytes[] = {0x12, 0x34, 0xff};
  f1ap_pos_assistance_control_t control = {.transaction_id = 17, .start = true, .has_cell = true,
      .cell = {.plmn = cell->plmn, .nr_cellid = 123}};
  DevAssert(fixture(bytes, sizeof(bytes), 16, &control.assistance, &control.assistance_length));
  direct.pos_assistance_control(-1, &control);
  NR_COMMON_channels_t *cc = &cell->common_channels;
  DevAssert(cc->pos_sib_bcch_length > 0 && cc->pos_sib_periodicity == 16 && !cc->pos_sib_active);
  uint8_t payload[sizeof(cc->pos_sib_bcch_pdu)];
  memcpy(payload, cc->pos_sib_bcch_pdu, sizeof(payload));
  const int length = cc->pos_sib_bcch_length;
  pos_assistance_lost_connection();
  DevAssert(!cc->pos_sib_bcch_length && !cc->pos_sib_active);
  deliver_f1(&control);
  DevAssert(cc->pos_sib_bcch_length == length && cc->pos_sib_periodicity == 16 &&
            !memcmp(payload, cc->pos_sib_bcch_pdu, length));
  control.cell.nr_cellid++;
  deliver_f1(&control);
  DevAssert(cc->pos_sib_bcch_length == length && !memcmp(payload, cc->pos_sib_bcch_pdu, length));
  control.cell.nr_cellid--;
  free(control.assistance);
  const uint8_t replacement[] = {0x56};
  DevAssert(fixture(replacement, sizeof(replacement), 32,
                                      &control.assistance, &control.assistance_length));
  deliver_f1(&control);
  DevAssert(cc->pos_sib_periodicity == 32 &&
            (cc->pos_sib_bcch_length != length || memcmp(payload, cc->pos_sib_bcch_pdu, length)));
  free(control.assistance);
  control.assistance = NULL;
  control.assistance_length = 0;
  control.start = false;
  deliver_f1(&control);
  direct.pos_assistance_control(-1, &control);
  DevAssert(!cc->pos_sib_bcch_length && !cc->pos_sib_active);
  pos_assistance_lost_connection();
  DevAssert(pthread_mutex_destroy(&mac->sched_lock) == 0);
  RC.nrmac = saved;
  seq_arr_free(&mac->cells, NULL);
  free(mac);
}
