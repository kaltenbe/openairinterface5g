/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#include "intertask_interface.h"
#include "openair3/NRPPA/nrppa_common.h"
#include "openair3/NRPPA/nrppa_gNB_handlers.h"
#include "openair3/NRPPA/nrppa_assistance_control.h"
#include "openair3/NRPPA/nrppa_pos_assistance.h"
#include "NRPPA_InitiatingMessage.h"
#include "NRPPA_ProtocolIE-Field.h"
#include "aper_encoder.h"
#include <assert.h>
#include <string.h>

static MessageDef *queued;
MessageDef *itti_alloc_new_message(task_id_t origin, instance_t instance, MessagesIds id)
{
  assert(origin == TASK_NRPPA && id == NRPPA_ASSISTANCE_CONTROL);
  return calloc(1, sizeof(MessageDef));
}
int itti_send_msg_to_task(task_id_t task, instance_t instance, MessageDef *message)
{
  assert(task == TASK_RRC_GNB && instance == 3 && !queued);
  queued = message;
  return 0;
}
#define STUB(name) int name(nrppa_gnb_ue_info_t *info, const NRPPA_NRPPA_PDU_t *pdu) { return -1; }
STUB(nrppa_gNB_handle_positioning_information_request)
STUB(nrppa_gNB_handle_measurement_request)
STUB(nrppa_gNB_handle_trp_information_request)
STUB(nrppa_gNB_handle_positioning_activation_request)

int main(void)
{
  logInit();
  NRPPA_InitiatingMessage_t message = {.procedureCode = NRPPA_ProcedureCode_id_assistanceInformationControl,
    .criticality = NRPPA_Criticality_reject, .nrppatransactionID = 300,
    .value.present = NRPPA_InitiatingMessage__value_PR_AssistanceInformationControl};
  NRPPA_NRPPA_PDU_t pdu = {.present = NRPPA_NRPPA_PDU_PR_initiatingMessage, .choice.initiatingMessage = &message};
  NRPPA_AssistanceInformationControl_IEs_t ie = {.id = NRPPA_ProtocolIE_ID_id_Broadcast,
    .criticality = NRPPA_Criticality_reject,
    .value.present = NRPPA_AssistanceInformationControl_IEs__value_PR_Broadcast,
    .value.choice.Broadcast = NRPPA_Broadcast_stop};
  assert(asn_sequence_add(&message.value.choice.AssistanceInformationControl.protocolIEs.list, &ie) == 0);
  void *wire = NULL;
  ssize_t size = aper_encode_to_new_buffer(&asn_DEF_NRPPA_NRPPA_PDU, NULL, &pdu, &wire);
  assert(size > 1);
  ngap_downlink_non_ue_associated_nrppa_t incoming = {0};
  incoming.nrppa_pdu.buf = wire;
  incoming.nrppa_pdu.len = size;
  incoming.routing_id.buf = malloc(1);
  incoming.routing_id.len = 1;
  assert(nrppa_handle_downlink_non_ue_associated_nrppa_transport(3, &incoming) == 0);
  assert(queued && NRPPA_ASSISTANCE_CONTROL(queued).transaction_id == 300 && !NRPPA_ASSISTANCE_CONTROL(queued).start);
  nrppa_free_assistance_control(&NRPPA_ASSISTANCE_CONTROL(queued));
  free(queued);
  queued = NULL;
  uint8_t bytes[] = {0x42};
  SystemInformation__Member system = {0};
  PosSIBs__Member sib = {.posSIB_Type = NRPPA_PosSIB_Type_posSibType6_1};
  PosSIB_Segments__Member segment = {.assistanceDataSIBelement = {.buf = bytes, .size = 1}};
  NRPPA_AssistanceInformationControl_IEs_t assistance = {.id = NRPPA_ProtocolIE_ID_id_Assistance_Information,
    .criticality = NRPPA_Criticality_reject,
    .value.present = NRPPA_AssistanceInformationControl_IEs__value_PR_Assistance_Information};
  assert(asn_sequence_add(&assistance.value.choice.Assistance_Information.systemInformation.list, &system) == 0);
  assert(asn_sequence_add(&system.posSIBs.list, &sib) == 0);
  assert(asn_sequence_add(&sib.posSIB_Segments.list, &segment) == 0);
  assert(asn_sequence_add(&message.value.choice.AssistanceInformationControl.protocolIEs.list, &assistance) == 0);
  ie.value.choice.Broadcast = NRPPA_Broadcast_start;
  wire = NULL;
  size = aper_encode_to_new_buffer(&asn_DEF_NRPPA_NRPPA_PDU, NULL, &pdu, &wire);
  assert(size > 0);
  incoming.nrppa_pdu.buf = wire;
  incoming.nrppa_pdu.len = size;
  incoming.routing_id.buf = malloc(1);
  assert(nrppa_handle_downlink_non_ue_associated_nrppa_transport(3, &incoming) == 0);
  bytes[0] = 0;
  uint8_t *copied_segment = NULL;
  size_t copied_len = 0;
  uint32_t period = 0;
  assert(queued && nrppa_decode_pos_assistance(NRPPA_ASSISTANCE_CONTROL(queued).assistance,
                                               NRPPA_ASSISTANCE_CONTROL(queued).assistance_len,
                                               &copied_segment, &copied_len, &period));
  assert(copied_len == 1 && copied_segment[0] == 0x42 && period == 8);
  free(copied_segment);
  nrppa_free_assistance_control(&NRPPA_ASSISTANCE_CONTROL(queued));
  free(queued);
  queued = NULL;
  free(assistance.value.choice.Assistance_Information.systemInformation.list.array);
  free(system.posSIBs.list.array);
  free(sib.posSIB_Segments.list.array);
  incoming.nrppa_pdu.buf = malloc(1);
  incoming.nrppa_pdu.buf[0] = 0xff;
  incoming.nrppa_pdu.len = 1;
  incoming.routing_id.buf = malloc(1);
  assert(nrppa_handle_downlink_non_ue_associated_nrppa_transport(3, &incoming) < 0 && !queued);
  free(message.value.choice.AssistanceInformationControl.protocolIEs.list.array);
  logTerm();
  return 0;
}
