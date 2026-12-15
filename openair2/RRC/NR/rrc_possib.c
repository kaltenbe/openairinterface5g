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

static bool add_pos_sib(NR_PosSystemInformation_r16_IEs_t *info, const nr_rrc_pos_sib_segment_t *segment, bool location)
{
  if (!segment)
    return true;
  if (!segment->data || !segment->len || segment->len > INT_MAX)
    return false;
  NR_SIBpos_r16_t *sibpos = calloc_or_fail(1, sizeof(*sibpos));
  if (OCTET_STRING_fromBuf(&sibpos->assistanceDataSIB_Element_r16, (const char *)segment->data, segment->len) != 0) {
    ASN_STRUCT_FREE(asn_DEF_NR_SIBpos_r16, sibpos);
    return false;
  }

  PosSystemInformation_r16_IEs__posSIB_TypeAndInfo_r16__Member *member = calloc_or_fail(1, sizeof(*member));
  if (location) {
    member->present = NR_PosSystemInformation_r16_IEs__posSIB_TypeAndInfo_r16__Member_PR_posSib6_2_r16;
    member->choice.posSib6_2_r16 = sibpos;
  } else {
    member->present = NR_PosSystemInformation_r16_IEs__posSIB_TypeAndInfo_r16__Member_PR_posSib6_1_r16;
    member->choice.posSib6_1_r16 = sibpos;
  }
  asn1cSeqAdd(&info->posSIB_TypeAndInfo_r16.list, member);
  return true;
}

NR_BCCH_DL_SCH_Message_t *create_rrc_pos_si(const nr_rrc_pos_sib_segment_t *prs,
                                           const nr_rrc_pos_sib_segment_t *location)
{
  if (!prs && !location)
    return NULL;
  NR_PosSystemInformation_r16_IEs_t *pos_information = calloc_or_fail(1, sizeof(*pos_information));
  if (!add_pos_sib(pos_information, prs, false) || !add_pos_sib(pos_information, location, true)) {
    ASN_STRUCT_FREE(asn_DEF_NR_PosSystemInformation_r16_IEs, pos_information);
    return NULL;
  }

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

bool nr_rrc_set_possib_schedule(NR_SIB1_t *sib1, int count, const nr_rrc_pos_si_schedule_t schedule[count])
{
  if (!sib1 || !sib1->si_SchedulingInfo || count < 1 || count > NR_MAX_POS_SI)
    return false;

  NR_PosSI_SchedulingInfo_r16_t *pos_schedule = calloc_or_fail(1, sizeof(*pos_schedule));
  unsigned seen = 0;
  for (int i = 0; i < count; i++) {
    long periodicity;
    unsigned types = schedule[i].types;
    if (!types || (types & ~(NR_POS_SIB_6_1 | NR_POS_SIB_6_2)) || (seen & types)
        || !get_pos_sib_periodicity(schedule[i].period_frames, &periodicity)) {
      ASN_STRUCT_FREE(asn_DEF_NR_PosSI_SchedulingInfo_r16, pos_schedule);
      return false;
    }
    seen |= types;
    NR_PosSchedulingInfo_r16_t *entry = calloc_or_fail(1, sizeof(*entry));
    entry->posSI_Periodicity_r16 = periodicity;
    entry->posSI_BroadcastStatus_r16 = NR_PosSchedulingInfo_r16__posSI_BroadcastStatus_r16_broadcasting;
    if (types & NR_POS_SIB_6_1) {
      NR_PosSIB_Type_r16_t *mapping = calloc_or_fail(1, sizeof(*mapping));
      mapping->posSibType_r16 = NR_PosSIB_Type_r16__posSibType_r16_posSibType6_1;
      asn1cSeqAdd(&entry->posSIB_MappingInfo_r16.list, mapping);
    }
    if (types & NR_POS_SIB_6_2) {
      NR_PosSIB_Type_r16_t *mapping = calloc_or_fail(1, sizeof(*mapping));
      mapping->posSibType_r16 = NR_PosSIB_Type_r16__posSibType_r16_posSibType6_2;
      asn1cSeqAdd(&entry->posSIB_MappingInfo_r16.list, mapping);
    }
    asn1cSeqAdd(&pos_schedule->posSchedulingInfoList_r16.list, entry);
  }

  NR_SIB1_v1610_IEs_t *sib1_v1610 = sib1->nonCriticalExtension;
  if (!sib1_v1610) {
    sib1_v1610 = calloc_or_fail(1, sizeof(*sib1_v1610));
    sib1->nonCriticalExtension = sib1_v1610;
  }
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
