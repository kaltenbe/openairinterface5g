/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
/* Exercise the production F1 adapter with an in-process ITTI mailbox. */
#include "../mac_rrc_dl_f1ap.c"

static MessageDef *queued;

MessageDef *itti_alloc_new_message(task_id_t origin, instance_t instance, MessagesIds id)
{
  AssertFatal(origin == TASK_RRC_GNB && instance == 0 && id == F1AP_POS_ASSISTANCE_CONTROL,
              "unexpected ITTI envelope\n");
  MessageDef *message = calloc_or_fail(1, sizeof(*message));
  message->ittiMsgHeader.messageId = id;
  return message;
}

int itti_send_msg_to_task(task_id_t task, instance_t instance, MessageDef *message)
{
  AssertFatal(task == TASK_CU_F1 && instance == 0 && !queued, "unexpected ITTI destination\n");
  queued = message;
  return 0;
}

int main(void)
{
  uint8_t bytes[] = {0x00, 0x42, 0xff};
  f1ap_pos_assistance_control_t original = {
      .transaction_id = 17, .start = true, .has_cell = true,
      .cell = {.plmn = {.mcc = 208, .mnc = 95, .mnc_digit_length = 2}, .nr_cellid = 0x123456789},
      .assistance = bytes, .assistance_length = sizeof(bytes)};
  for (int start = 0; start < 2; ++start) {
    original.start = start;
    original.assistance = start ? bytes : NULL;
    original.assistance_length = start ? sizeof(bytes) : 0;
    pos_assistance_control_f1ap(42, &original);
    AssertFatal(queued && queued->ittiMsgHeader.originInstance == 42, "association changed\n");
    f1ap_pos_assistance_control_t *received = &F1AP_POS_ASSISTANCE_CONTROL(queued);
    AssertFatal(eq_pos_assistance_control(&original, received), "message changed in transport\n");
    if (start) {
      AssertFatal(received->assistance != bytes, "transport borrowed caller memory\n");
      bytes[0] = 0x7f;
      AssertFatal(received->assistance[0] == 0, "caller mutation changed queued payload\n");
    }
    free_pos_assistance_control(received);
    AssertFatal(!received->assistance && !received->assistance_length, "receiver did not clear ownership\n");
    free(queued);
    queued = NULL;
  }
  return 0;
}
