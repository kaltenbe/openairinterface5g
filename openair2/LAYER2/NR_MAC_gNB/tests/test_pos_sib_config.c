/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */

#include "NR_MAC_gNB/mac_proto.h"
#include "NR_MAC_gNB/nr_radio_config.h"
#include "common/utils/oai_asn1.h"
#include "openair2/RRC/NR/rrc_possib.h"
#include "uper_decoder.h"
#include "uper_encoder.h"

static NR_BCCH_DL_SCH_Message_t *make_sib1(void)
{
  NR_BCCH_DL_SCH_Message_t *message = calloc_or_fail(1, sizeof(*message));
  message->message.present = NR_BCCH_DL_SCH_MessageType_PR_c1;
  message->message.choice.c1 = calloc_or_fail(1, sizeof(*message->message.choice.c1));
  message->message.choice.c1->present = NR_BCCH_DL_SCH_MessageType__c1_PR_systemInformationBlockType1;
  NR_SIB1_t *sib1 = calloc_or_fail(1, sizeof(*sib1));
  message->message.choice.c1->choice.systemInformationBlockType1 = sib1;
  NR_PLMN_IdentityInfo_t *info = calloc_or_fail(1, sizeof(*info));
  info->cellIdentity.buf = calloc_or_fail(5, 1);
  info->cellIdentity.size = 5;
  info->cellIdentity.bits_unused = 4;
  NR_PLMN_Identity_t *plmn = calloc_or_fail(1, sizeof(*plmn));
  for (int i = 0; i < 2; i++) {
    long *digit;
    asn1cCallocOne(digit, 1);
    asn1cSeqAdd(&plmn->mnc.list, digit);
  }
  asn1cSeqAdd(&info->plmn_IdentityList.list, plmn);
  asn1cSeqAdd(&sib1->cellAccessRelatedInfo.plmn_IdentityInfoList.list, info);
  return message;
}

static NR_BCCH_DL_SCH_Message_t *make_pos_sib(const uint8_t *bytes, size_t len, unsigned type)
{
  const nr_rrc_pos_sib_segment_t segment = {.data = bytes, .len = len};
  return type == NR_POS_SIB_6_1 ? create_rrc_pos_si(&segment, NULL) : create_rrc_pos_si(NULL, &segment);
}

static bool configure_pos_sib(nr_cell_sched_t *cell, const NR_BCCH_DL_SCH_Message_t *message, uint32_t period)
{
  const nr_rrc_pos_si_schedule_t schedule = {.types = NR_POS_SIB_6_1, .period_frames = period};
  return nr_mac_configure_pos_sib(cell, 1, &message, &schedule);
}

static void test_other_si_update(uint16_t pos_period, bool expected_active)
{
  nr_cell_sched_t *cell = calloc_or_fail(1, sizeof(*cell));
  NR_COMMON_channels_t *cc = &cell->common_channels;
  cc->sib1 = make_sib1();
  if (expected_active) {
    NR_BCCH_DL_SCH_Message_t *pending = make_pos_sib((const uint8_t[]){0x12}, 1, NR_POS_SIB_6_1);
    AssertFatal(configure_pos_sib(cell, pending, pos_period), "pending configuration failed\n");
    AssertFatal(!cc->pos_sib_active && cc->pos_si[0].length > 0, "pending payload activated too early\n");
    ASN_STRUCT_FREE(asn_DEF_NR_BCCH_DL_SCH_Message, pending);
  } else {
    cc->pos_si_count = 1;
    cc->pos_si[0].length = 1;
    cc->pos_si[0].schedule = (nr_rrc_pos_si_schedule_t){.types = NR_POS_SIB_6_1, .period_frames = pos_period};
  }

  NR_SIB2_t sib2 = {0};
  sib2.intraFreqCellReselectionInfo.q_RxLevMin = -65;
  uint8_t buffer[128];
  asn_enc_rval_t enc = uper_encode_to_buffer(&asn_DEF_NR_SIB2, NULL, &sib2, buffer, sizeof(buffer));
  AssertFatal(enc.encoded > 0, "cannot encode test SIB2\n");
  const f1ap_sib_msg_t cu_sib = {.SI_type = NR_SIB_2, .SI_container = {.buf = buffer, .len = (enc.encoded + 7) / 8}};
  AssertFatal(nr_mac_configure_other_sib(cell, 1, &cu_sib), "ordinary SI update must be reported independently of PosSI\n");
  AssertFatal(cc->pos_sib_active == expected_active, "unexpected PosSI activation state\n");
  AssertFatal(cc->other_sib_bcch_length[0] > 0, "ordinary SI payload missing\n");
  if (expected_active) {
    NR_BCCH_DL_SCH_Message_t *first = make_pos_sib((const uint8_t[]){0x12}, 1, NR_POS_SIB_6_1);
    NR_BCCH_DL_SCH_Message_t *replacement = make_pos_sib((const uint8_t[]){0x34}, 1, NR_POS_SIB_6_1);
    AssertFatal(configure_pos_sib(cell, first, 16), "PosSI start failed\n");
    const int old_length = cc->pos_si[0].length;
    uint8_t old_payload[sizeof(cc->pos_si[0].pdu)];
    memcpy(old_payload, cc->pos_si[0].pdu, old_length);
    AssertFatal(!configure_pos_sib(cell, replacement, 7), "invalid periodicity accepted\n");
    AssertFatal(cc->pos_sib_active && cc->pos_si[0].length == old_length &&
                    !memcmp(old_payload, cc->pos_si[0].pdu, old_length), "failed update changed active payload\n");
    AssertFatal(configure_pos_sib(cell, replacement, 32), "PosSI replacement failed\n");
    AssertFatal(cc->pos_sib_active && cc->pos_si[0].schedule.period_frames == 32 &&
                    (cc->pos_si[0].length != old_length || memcmp(old_payload, cc->pos_si[0].pdu, old_length)),
                "PosSI replacement did not update payload and period\n");
    NR_BCCH_DL_SCH_Message_t invalid = {0};
    AssertFatal(!configure_pos_sib(cell, &invalid, 32), "invalid ASN.1 update accepted\n");
    uint8_t oversized[1024] = {0};
    NR_BCCH_DL_SCH_Message_t *large = make_pos_sib(oversized, sizeof(oversized), NR_POS_SIB_6_1);
    AssertFatal(!configure_pos_sib(cell, large, 32), "oversized update accepted\n");
    AssertFatal(cc->pos_sib_active && cc->pos_si[0].schedule.period_frames == 32, "invalid update changed state\n");
    ASN_STRUCT_FREE(asn_DEF_NR_BCCH_DL_SCH_Message, large);
    AssertFatal(nr_mac_configure_other_sib(cell, 1, &cu_sib) && cc->pos_sib_active,
                "ordinary SI refresh deactivated PosSI\n");
    NR_BCCH_DL_SCH_Message_t *location = make_pos_sib((const uint8_t[]){0xab}, 1, NR_POS_SIB_6_2);
    const NR_BCCH_DL_SCH_Message_t *messages[] = {replacement, location};
    nr_rrc_pos_si_schedule_t schedule[] = {{.types = NR_POS_SIB_6_1, .period_frames = 32},
                                          {.types = NR_POS_SIB_6_2, .period_frames = 16}};
    AssertFatal(nr_mac_configure_pos_sib(cell, 2, messages, schedule), "two-entry update failed\n");
    AssertFatal(cc->pos_si_count == 2 && cc->pos_si[1].length > 0, "second payload missing\n");
    schedule[1].period_frames = 7;
    AssertFatal(!nr_mac_configure_pos_sib(cell, 2, messages, schedule)
                    && cc->pos_si_count == 2 && cc->pos_si[1].schedule.period_frames == 16,
                "invalid second entry changed active schedule\n");
    ASN_STRUCT_FREE(asn_DEF_NR_BCCH_DL_SCH_Message, location);
    ASN_STRUCT_FREE(asn_DEF_NR_BCCH_DL_SCH_Message, first);
    ASN_STRUCT_FREE(asn_DEF_NR_BCCH_DL_SCH_Message, replacement);
  }

  NR_BCCH_DL_SCH_Message_t *decoded = NULL;
  asn_dec_rval_t dec =
      uper_decode_complete(NULL, &asn_DEF_NR_BCCH_DL_SCH_Message, (void **)&decoded, cc->sib1_bcch_pdu, cc->sib1_bcch_length);
  AssertFatal(dec.code == RC_OK, "updated SIB1 cannot be decoded\n");
  NR_SIB1_t *sib1 = decoded->message.choice.c1->choice.systemInformationBlockType1;
  AssertFatal(sib1->si_SchedulingInfo && sib1->si_SchedulingInfo->schedulingInfoList.list.count == 1,
              "ordinary SI schedule missing from broadcast SIB1\n");
  const bool has_pos_schedule = sib1->nonCriticalExtension && sib1->nonCriticalExtension->posSI_SchedulingInfo_r16;
  AssertFatal(has_pos_schedule == expected_active, "broadcast PosSI schedule disagrees with activation state\n");
  if (expected_active)
    AssertFatal(sib1->nonCriticalExtension->posSI_SchedulingInfo_r16->posSchedulingInfoList_r16.list.count == 2,
                "second active schedule missing from broadcast SIB1\n");
  ASN_STRUCT_FREE(asn_DEF_NR_BCCH_DL_SCH_Message, decoded);
  AssertFatal(nr_mac_stop_pos_sib(cell), "PosSI stop failed\n");
  AssertFatal(nr_mac_stop_pos_sib(cell), "repeated PosSI stop failed\n");
  AssertFatal(!cc->pos_sib_active && cc->pos_si_count == 0, "PosSI payload still active\n");
  decoded = NULL;
  dec = uper_decode_complete(NULL, &asn_DEF_NR_BCCH_DL_SCH_Message, (void **)&decoded, cc->sib1_bcch_pdu, cc->sib1_bcch_length);
  AssertFatal(dec.code == RC_OK, "SIB1 after stop cannot be decoded\n");
  sib1 = decoded->message.choice.c1->choice.systemInformationBlockType1;
  AssertFatal(sib1->si_SchedulingInfo &&
                  (!sib1->nonCriticalExtension || !sib1->nonCriticalExtension->posSI_SchedulingInfo_r16),
              "PosSI remains scheduled after stop or ordinary SI was removed\n");
  ASN_STRUCT_FREE(asn_DEF_NR_BCCH_DL_SCH_Message, decoded);
  free_SIB1_NR(cc->sib1);
  free(cell);
}

int main(void)
{
  logInit();
  test_other_si_update(16, true);
  test_other_si_update(7, false);
  logTerm();
  return 0;
}
