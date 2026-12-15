/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */

#include "rrc_possib.h"

#include <limits.h>
#include "NR_BCCH-DL-SCH-Message.h"
#include "NR_SIB1.h"
#include "NR_PosSI-SchedulingInfo-r16.h"
#include "NR_PosSIB-Type-r16.h"
#include "common/utils/oai_asn1.h"
#include "common/utils/utils.h"

NR_BCCH_DL_SCH_Message_t *create_rrc_possib_from_segment(const uint8_t *segment, size_t length)
{
  if (!segment || !length || length > INT_MAX)
    return NULL;
  NR_SIBpos_r16_t *sibpos = calloc_or_fail(1, sizeof(*sibpos));
  if (OCTET_STRING_fromBuf(&sibpos->assistanceDataSIB_Element_r16, (const char *)segment, length) != 0) {
    ASN_STRUCT_FREE(asn_DEF_NR_SIBpos_r16, sibpos);
    return NULL;
  }

  PosSystemInformation_r16_IEs__posSIB_TypeAndInfo_r16__Member *member = calloc_or_fail(1, sizeof(*member));
  member->present = NR_PosSystemInformation_r16_IEs__posSIB_TypeAndInfo_r16__Member_PR_posSib6_1_r16;
  member->choice.posSib6_1_r16 = sibpos;

  NR_PosSystemInformation_r16_IEs_t *pos_information = calloc_or_fail(1, sizeof(*pos_information));
  asn1cSeqAdd(&pos_information->posSIB_TypeAndInfo_r16.list, member);

  NR_SystemInformation_t *system_information = calloc_or_fail(1, sizeof(*system_information));
  system_information->criticalExtensions.present =
      NR_SystemInformation__criticalExtensions_PR_criticalExtensionsFuture_r16;
  system_information->criticalExtensions.choice.criticalExtensionsFuture_r16 =
      calloc_or_fail(1, sizeof(*system_information->criticalExtensions.choice.criticalExtensionsFuture_r16));
  system_information->criticalExtensions.choice.criticalExtensionsFuture_r16->present =
      NR_SystemInformation__criticalExtensions__criticalExtensionsFuture_r16_PR_posSystemInformation_r16;
  system_information->criticalExtensions.choice.criticalExtensionsFuture_r16->choice.posSystemInformation_r16 =
      pos_information;

  NR_BCCH_DL_SCH_Message_t *message = calloc_or_fail(1, sizeof(*message));
  message->message.present = NR_BCCH_DL_SCH_MessageType_PR_c1;
  message->message.choice.c1 = calloc_or_fail(1, sizeof(*message->message.choice.c1));
  message->message.choice.c1->present = NR_BCCH_DL_SCH_MessageType__c1_PR_systemInformation;
  message->message.choice.c1->choice.systemInformation = system_information;
  return message;
}

static bool get_pos_sib_periodicity(uint32_t frames, long *periodicity)
{
  switch (frames) {
    case 8:
      *periodicity = NR_PosSchedulingInfo_r16__posSI_Periodicity_r16_rf8;
      return true;
    case 16:
      *periodicity = NR_PosSchedulingInfo_r16__posSI_Periodicity_r16_rf16;
      return true;
    case 32:
      *periodicity = NR_PosSchedulingInfo_r16__posSI_Periodicity_r16_rf32;
      return true;
    case 64:
      *periodicity = NR_PosSchedulingInfo_r16__posSI_Periodicity_r16_rf64;
      return true;
    case 128:
      *periodicity = NR_PosSchedulingInfo_r16__posSI_Periodicity_r16_rf128;
      return true;
    case 256:
      *periodicity = NR_PosSchedulingInfo_r16__posSI_Periodicity_r16_rf256;
      return true;
    case 512:
      *periodicity = NR_PosSchedulingInfo_r16__posSI_Periodicity_r16_rf512;
      return true;
    default:
      return false;
  }
}

bool nr_rrc_possib_periodicity_supported(uint32_t frames)
{
  long periodicity;
  return get_pos_sib_periodicity(frames, &periodicity);
}

bool nr_rrc_set_possib_schedule(NR_SIB1_t *sib1, uint32_t frames)
{
  long periodicity;
  if (!sib1 || !sib1->si_SchedulingInfo || !get_pos_sib_periodicity(frames, &periodicity))
    return false;
  NR_SIB1_v1610_IEs_t *sib1_v1610 = sib1->nonCriticalExtension;
  if (!sib1_v1610) {
    sib1_v1610 = calloc_or_fail(1, sizeof(*sib1_v1610));
    sib1->nonCriticalExtension = sib1_v1610;
  }

  NR_PosSI_SchedulingInfo_r16_t *pos_schedule = calloc_or_fail(1, sizeof(*pos_schedule));
  NR_PosSchedulingInfo_r16_t *schedule_entry = calloc_or_fail(1, sizeof(*schedule_entry));
  schedule_entry->posSI_Periodicity_r16 = periodicity;
  schedule_entry->posSI_BroadcastStatus_r16 = NR_PosSchedulingInfo_r16__posSI_BroadcastStatus_r16_broadcasting;

  NR_PosSIB_Type_r16_t *mapping = calloc_or_fail(1, sizeof(*mapping));
  mapping->posSibType_r16 = NR_PosSIB_Type_r16__posSibType_r16_posSibType6_1;
  asn1cSeqAdd(&schedule_entry->posSIB_MappingInfo_r16.list, mapping);
  asn1cSeqAdd(&pos_schedule->posSchedulingInfoList_r16.list, schedule_entry);

  NR_PosSI_SchedulingInfo_r16_t *old_schedule = sib1_v1610->posSI_SchedulingInfo_r16;
  sib1_v1610->posSI_SchedulingInfo_r16 = pos_schedule;

  ASN_STRUCT_FREE(asn_DEF_NR_PosSI_SchedulingInfo_r16, old_schedule);
  return true;
}

void nr_rrc_remove_possib_schedule(NR_SIB1_t *sib1)
{
  if (!sib1 || !sib1->nonCriticalExtension)
    return;
  NR_SIB1_v1610_IEs_t *ext = sib1->nonCriticalExtension;
  ASN_STRUCT_FREE(asn_DEF_NR_PosSI_SchedulingInfo_r16, ext->posSI_SchedulingInfo_r16);
  ext->posSI_SchedulingInfo_r16 = NULL;
}
