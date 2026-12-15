/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "common/utils/LOG/log.h"
#include "openair3/NRPPA/nrppa_assistance_control.h"
#include "NRPPA_NRPPA-PDU.h"
#include "openair3/NRPPA/nrppa_gNB_decoder.h"
#include "aper_encoder.h"
#include "NRPPA_InitiatingMessage.h"
#include "NRPPA_ProtocolIE-Field.h"
#include "NRPPA_NG-RAN-CGI.h"

int main(void)
{
  logInit();
  NRPPA_InitiatingMessage_t msg = {0};
  NRPPA_NRPPA_PDU_t pdu = {.present = NRPPA_NRPPA_PDU_PR_initiatingMessage, .choice.initiatingMessage = &msg};
  msg.procedureCode = NRPPA_ProcedureCode_id_assistanceInformationControl;
  msg.criticality = NRPPA_Criticality_reject;
  msg.nrppatransactionID = 32767;
  msg.value.present = NRPPA_InitiatingMessage__value_PR_AssistanceInformationControl;
  NRPPA_AssistanceInformationControl_t *ctrl = &msg.value.choice.AssistanceInformationControl;
  NRPPA_AssistanceInformationControl_IEs_t broadcast = {.id = NRPPA_ProtocolIE_ID_id_Broadcast,
    .criticality = NRPPA_Criticality_reject,
    .value.present = NRPPA_AssistanceInformationControl_IEs__value_PR_Broadcast};
  broadcast.value.choice.Broadcast = NRPPA_Broadcast_stop;
  assert(asn_sequence_add(&ctrl->protocolIEs.list, &broadcast) == 0);
  nrppa_assistance_control_t result;
  assert(nrppa_parse_assistance_control(&pdu, &result));
  assert(result.transaction_id == 32767 && !result.start && !result.cells_present && !result.assistance);
  nrppa_free_assistance_control(&result);
  void *wire = NULL;
  ssize_t wire_length = aper_encode_to_new_buffer(&asn_DEF_NRPPA_NRPPA_PDU, NULL, &pdu, &wire);
  assert(wire_length > 1);
  NRPPA_NRPPA_PDU_t decoded = {0};
  assert(nrppa_gNB_decode_pdu(&decoded, wire, wire_length) == 0);
  assert(nrppa_parse_assistance_control(&decoded, &result));
  assert(!result.start && result.transaction_id == 32767);
  nrppa_free_assistance_control(&result);
  ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_NRPPA_NRPPA_PDU, &decoded);
  memset(&decoded, 0, sizeof(decoded));
  assert(nrppa_gNB_decode_pdu(&decoded, wire, wire_length - 1) < 0);
  ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_NRPPA_NRPPA_PDU, &decoded);
  free(wire);
  broadcast.value.choice.Broadcast = NRPPA_Broadcast_start;
  assert(!nrppa_parse_assistance_control(&pdu, &result));
  NRPPA_AssistanceInformationControl_IEs_t assistance = {.id = NRPPA_ProtocolIE_ID_id_Assistance_Information,
    .criticality = NRPPA_Criticality_reject,
    .value.present = NRPPA_AssistanceInformationControl_IEs__value_PR_Assistance_Information};
  SystemInformation__Member system = {0};
  PosSIBs__Member sib = {.posSIB_Type = NRPPA_PosSIB_Type_posSibType6_1};
  uint8_t payload[] = {0x42};
  PosSIB_Segments__Member segment = {.assistanceDataSIBelement = {.buf = payload, .size = 1}};
  assert(asn_sequence_add(&assistance.value.choice.Assistance_Information.systemInformation.list, &system) == 0);
  assert(asn_sequence_add(&system.posSIBs.list, &sib) == 0);
  assert(asn_sequence_add(&sib.posSIB_Segments.list, &segment) == 0);
  assert(asn_sequence_add(&ctrl->protocolIEs.list, &assistance) == 0);
  assert(nrppa_parse_assistance_control(&pdu, &result));
  assert(result.start && result.assistance && result.assistance_len);
  nrppa_assistance_control_t assistance_copy;
  assert(nrppa_copy_assistance_control(&result, &assistance_copy));
  assert(assistance_copy.assistance != result.assistance && assistance_copy.assistance_len == result.assistance_len);
  assert(!memcmp(assistance_copy.assistance, result.assistance, result.assistance_len));
  nrppa_free_assistance_control(&result);
  assert(assistance_copy.assistance && assistance_copy.assistance_len);
  nrppa_free_assistance_control(&assistance_copy);
  asn_sequence_del(&ctrl->protocolIEs.list, 1, 0);
  free(assistance.value.choice.Assistance_Information.systemInformation.list.array);
  free(system.posSIBs.list.array);
  free(sib.posSIB_Segments.list.array);
  broadcast.value.choice.Broadcast = NRPPA_Broadcast_stop;
  assert(asn_sequence_add(&ctrl->protocolIEs.list, &broadcast) == 0);
  assert(!nrppa_parse_assistance_control(&pdu, &result));
  asn_sequence_del(&ctrl->protocolIEs.list, 1, 0);
  msg.nrppatransactionID = 32768;
  assert(!nrppa_parse_assistance_control(&pdu, &result));
  msg.nrppatransactionID = 256;
  msg.procedureCode = NRPPA_ProcedureCode_id_Measurement;
  assert(!nrppa_parse_assistance_control(&pdu, &result));
  msg.procedureCode = NRPPA_ProcedureCode_id_assistanceInformationControl;
  msg.criticality = NRPPA_Criticality_ignore;
  assert(!nrppa_parse_assistance_control(&pdu, &result));
  msg.criticality = NRPPA_Criticality_reject;
  broadcast.value.present = NRPPA_AssistanceInformationControl_IEs__value_PR_NOTHING;
  assert(!nrppa_parse_assistance_control(&pdu, &result));
  broadcast.value.present = NRPPA_AssistanceInformationControl_IEs__value_PR_Broadcast;
  broadcast.criticality = NRPPA_Criticality_ignore;
  assert(!nrppa_parse_assistance_control(&pdu, &result));
  broadcast.criticality = NRPPA_Criticality_reject;
  pdu.present = NRPPA_NRPPA_PDU_PR_successfulOutcome;
  assert(!nrppa_parse_assistance_control(&pdu, &result));
  pdu.present = NRPPA_NRPPA_PDU_PR_initiatingMessage;
  NRPPA_AssistanceInformationControl_IEs_t cells = {.id = NRPPA_ProtocolIE_ID_id_PositioningBroadcastCells,
    .criticality = NRPPA_Criticality_reject,
    .value.present = NRPPA_AssistanceInformationControl_IEs__value_PR_PositioningBroadcastCells};
  uint8_t plmn[] = {0x02, 0xf8, 0x39};
  uint8_t cell_id[] = {0x12, 0x34, 0x56, 0x78, 0x90};
  NRPPA_NG_RAN_CGI_t cgi = {.pLMN_Identity = {.buf = plmn, .size = 3},
    .nG_RANcell = {.present = NRPPA_NG_RANCell_PR_nR_CellID,
                   .choice.nR_CellID = {.buf = cell_id, .size = 5, .bits_unused = 4}}};
  assert(asn_sequence_add(&cells.value.choice.PositioningBroadcastCells.list, &cgi) == 0);
  assert(asn_sequence_add(&ctrl->protocolIEs.list, &cells) == 0);
  assert(nrppa_parse_assistance_control(&pdu, &result));
  assert(result.cells_present && result.cell_count == 1 && result.cells[0].nr_cell_id == 0x123456789ULL);
  assert(!memcmp(result.cells[0].plmn, plmn, 3));
  nrppa_assistance_control_t copied;
  assert(nrppa_copy_assistance_control(&result, &copied));
  assert(copied.cells != result.cells && copied.cells[0].nr_cell_id == result.cells[0].nr_cell_id);
  cell_id[0] = 0;
  assert(result.cells[0].nr_cell_id == 0x123456789ULL);
  nrppa_free_assistance_control(&result);
  assert(copied.cells[0].nr_cell_id == 0x123456789ULL);
  nrppa_free_assistance_control(&copied);
  cgi.nG_RANcell.present = NRPPA_NG_RANCell_PR_eUTRA_CellID;
  assert(!nrppa_parse_assistance_control(&pdu, &result));
  assert(!result.cells && !result.assistance);
  free(cells.value.choice.PositioningBroadcastCells.list.array);
  free(ctrl->protocolIEs.list.array);
  logTerm();
  return 0;
}
