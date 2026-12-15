/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#include "../rrc_possib.h"
#include "NR_BCCH-DL-SCH-Message.h"
#include "NR_SIB1.h"
#include "NR_SIB1-v1610-IEs.h"
#include "NR_PosSI-SchedulingInfo-r16.h"
#include "NR_PosSchedulingInfo-r16.h"
#include "NR_SI-SchedulingInfo.h"
#include "common/utils/oai_asn1.h"
#include "common/utils/utils.h"
#include "uper_decoder.h"
#include "uper_encoder.h"

int main(void)
{
  const uint8_t segment[] = {0x12, 0x34, 0xff};
  AssertFatal(!create_rrc_possib_from_segment(NULL, 1), "null input accepted\n");
  AssertFatal(!create_rrc_possib_from_segment(segment, 0), "empty input accepted\n");
  NR_BCCH_DL_SCH_Message_t *message = create_rrc_possib_from_segment(segment, sizeof(segment));
  AssertFatal(message, "constructor failed\n");
  uint8_t buffer[256] = {0};
  asn_enc_rval_t enc = uper_encode_to_buffer(&asn_DEF_NR_BCCH_DL_SCH_Message, NULL, message, buffer, sizeof(buffer));
  AssertFatal(enc.encoded > 0, "BCCH encoding failed\n");
  NR_BCCH_DL_SCH_Message_t *decoded = NULL;
  asn_dec_rval_t dec = uper_decode_complete(NULL, &asn_DEF_NR_BCCH_DL_SCH_Message,
                                           (void **)&decoded, buffer, (enc.encoded + 7) / 8);
  AssertFatal(dec.code == RC_OK, "BCCH decoding failed\n");
  NR_PosSystemInformation_r16_IEs_t *pos = decoded->message.choice.c1->choice.systemInformation
      ->criticalExtensions.choice.criticalExtensionsFuture_r16->choice.posSystemInformation_r16;
  AssertFatal(pos->posSIB_TypeAndInfo_r16.list.count == 1, "unexpected PosSIB count\n");
  OCTET_STRING_t *payload = &pos->posSIB_TypeAndInfo_r16.list.array[0]->choice.posSib6_1_r16->assistanceDataSIB_Element_r16;
  AssertFatal(payload->size == sizeof(segment) && !memcmp(payload->buf, segment, sizeof(segment)), "payload changed\n");
  ASN_STRUCT_FREE(asn_DEF_NR_BCCH_DL_SCH_Message, message);
  ASN_STRUCT_FREE(asn_DEF_NR_BCCH_DL_SCH_Message, decoded);

  NR_SIB1_t sib1 = {0};
  AssertFatal(!nr_rrc_set_possib_schedule(&sib1, 16) && !sib1.nonCriticalExtension, "missing ordinary SI accepted\n");
  sib1.si_SchedulingInfo = calloc_or_fail(1, sizeof(*sib1.si_SchedulingInfo));
  NR_SI_SchedulingInfo_t *ordinary = sib1.si_SchedulingInfo;
  sib1.nonCriticalExtension = calloc_or_fail(1, sizeof(*sib1.nonCriticalExtension));
  asn1cCallocOne(sib1.nonCriticalExtension->idleModeMeasurementsNR_r16, 0);
  long *unrelated = sib1.nonCriticalExtension->idleModeMeasurementsNR_r16;
  for (uint32_t frames = 8, index = 0; frames <= 512; frames *= 2, ++index) {
    AssertFatal(nr_rrc_set_possib_schedule(&sib1, frames), "schedule insertion failed\n");
    NR_PosSI_SchedulingInfo_r16_t *schedule = sib1.nonCriticalExtension->posSI_SchedulingInfo_r16;
    AssertFatal(schedule->posSchedulingInfoList_r16.list.count == 1 &&
                    schedule->posSchedulingInfoList_r16.list.array[0]->posSI_Periodicity_r16 == index,
                "incorrect period\n");
    memset(buffer, 0, sizeof(buffer));
    enc = uper_encode_to_buffer(&asn_DEF_NR_PosSI_SchedulingInfo_r16, NULL, schedule, buffer, sizeof(buffer));
    AssertFatal(enc.encoded > 0, "schedule encoding failed\n");
    NR_PosSI_SchedulingInfo_r16_t *decoded_schedule = NULL;
    dec = uper_decode_complete(NULL, &asn_DEF_NR_PosSI_SchedulingInfo_r16,
                               (void **)&decoded_schedule, buffer, (enc.encoded + 7) / 8);
    AssertFatal(dec.code == RC_OK && decoded_schedule->posSchedulingInfoList_r16.list.count == 1 &&
                    decoded_schedule->posSchedulingInfoList_r16.list.array[0]->posSI_Periodicity_r16 == index,
                "schedule changed on the wire\n");
    ASN_STRUCT_FREE(asn_DEF_NR_PosSI_SchedulingInfo_r16, decoded_schedule);
    AssertFatal(!nr_rrc_set_possib_schedule(&sib1, 7) && sib1.nonCriticalExtension->posSI_SchedulingInfo_r16 == schedule,
                "invalid replacement mutated schedule\n");
    AssertFatal(sib1.si_SchedulingInfo == ordinary && sib1.nonCriticalExtension->idleModeMeasurementsNR_r16 == unrelated,
                "unrelated SIB1 data changed\n");
  }
  nr_rrc_remove_possib_schedule(&sib1);
  nr_rrc_remove_possib_schedule(&sib1);
  AssertFatal(!sib1.nonCriticalExtension->posSI_SchedulingInfo_r16 && sib1.si_SchedulingInfo == ordinary &&
                  sib1.nonCriticalExtension->idleModeMeasurementsNR_r16 == unrelated, "removal changed unrelated fields\n");
  ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_NR_SIB1, &sib1);
  return 0;
}
