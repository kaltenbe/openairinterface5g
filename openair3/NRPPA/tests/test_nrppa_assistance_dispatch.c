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
  // LMF Assistance Information Control captured from the vrtsim UL-TDoA scenario.
  static const uint8_t start_wire[] = {
    0x00, 0x07, 0x00, 0x00, 0x02, 0x5d, 0x00, 0x00, 0x02, 0x00, 0x18, 0x00,
    0x01, 0x00, 0x00, 0x17, 0x00, 0x51, 0x02, 0x08, 0x01, 0x20, 0x00, 0x24,
    0x40, 0x04, 0x20, 0x02, 0x05, 0x40, 0x00, 0x27, 0x10, 0x20, 0x80, 0x30,
    0x08, 0x00, 0x00, 0x20, 0x10, 0x00, 0x0e, 0x00, 0x01, 0x00, 0x00, 0xf0,
    0x10, 0x00, 0x00, 0x86, 0x24, 0xf0, 0x00, 0x00, 0x00, 0x20, 0x01, 0xc0,
    0x04, 0x00, 0x94, 0x00, 0x22, 0x40, 0x03, 0xe0, 0x80, 0x00, 0x00, 0x08,
    0x00, 0x00, 0x00, 0x00, 0x00, 0xa1, 0x40, 0x02, 0xda, 0x01, 0x90, 0x08,
    0x00, 0x00, 0x20, 0x10, 0x00, 0x0e, 0x00, 0x01, 0x12, 0x20, 0x01, 0x00,
    0x08, 0x00, 0x00,
  };
  incoming.nrppa_pdu.buf = malloc(sizeof(start_wire));
  memcpy(incoming.nrppa_pdu.buf, start_wire, sizeof(start_wire));
  incoming.nrppa_pdu.len = sizeof(start_wire);
  incoming.routing_id.buf = malloc(1);
  assert(nrppa_handle_downlink_non_ue_associated_nrppa_transport(3, &incoming) == 0);
  nrppa_pos_assistance_t decoded;
  assert(queued && NRPPA_ASSISTANCE_CONTROL(queued).start
         && nrppa_decode_pos_assistance(NRPPA_ASSISTANCE_CONTROL(queued).assistance,
                                        NRPPA_ASSISTANCE_CONTROL(queued).assistance_len, &decoded));
  assert(decoded.count == 2);
  assert(decoded.si[0].period_frames == 16 && decoded.si[1].period_frames == 16);
  assert(decoded.si[0].sib[NRPPA_POS_SIB_6_1].len == 36 && decoded.si[0].sib[NRPPA_POS_SIB_6_2].len == 0);
  assert(decoded.si[1].sib[NRPPA_POS_SIB_6_2].len == 34 && decoded.si[1].sib[NRPPA_POS_SIB_6_1].len == 0);
  nrppa_free_pos_assistance(&decoded);
  nrppa_free_assistance_control(&NRPPA_ASSISTANCE_CONTROL(queued));
  free(queued);
  queued = NULL;
  incoming.nrppa_pdu.buf = malloc(1);
  incoming.nrppa_pdu.buf[0] = 0xff;
  incoming.nrppa_pdu.len = 1;
  incoming.routing_id.buf = malloc(1);
  assert(nrppa_handle_downlink_non_ue_associated_nrppa_transport(3, &incoming) < 0 && !queued);
  free(message.value.choice.AssistanceInformationControl.protocolIEs.list.array);
  logTerm();
  return 0;
}
