/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#include "openair2/RRC/NR_UE/lpp_prs_ue.h"
#include "LPP_NR-DL-PRS-AssistanceData-r16.h"
#include "LPP_NR-DL-PRS-AssistanceDataPerFreq-r16.h"
#include "LPP_NR-DL-PRS-AssistanceDataPerTRP-r16.h"
#include "LPP_NR-DL-PRS-ResourceSet-r16.h"
#include "LPP_NR-DL-PRS-Resource-r16.h"
#include "common/utils/oai_asn1.h"
#include "common/utils/utils.h"
#include "common/utils/LOG/log.h"

int main(void)
{
  logInit();
  LPP_NR_DL_PRS_AssistanceData_r16_t assistance = {0};
  nr_ue_prs_configuration_t configuration;
  DevAssert(!lpp_nr_prs_assistance_to_configuration(NULL, NR_PRS_SOURCE_POS_SIB, &configuration));
  DevAssert(!lpp_nr_prs_assistance_to_configuration(&assistance, NR_PRS_SOURCE_POS_SIB, NULL));
  DevAssert(!lpp_nr_prs_assistance_to_configuration(&assistance, NR_PRS_SOURCE_POS_SIB, &configuration));
  LPP_NR_DL_PRS_AssistanceDataPerFreq_r16_t *frequency = calloc_or_fail(1, sizeof(*frequency));
  LPP_NR_DL_PRS_AssistanceDataPerTRP_r16_t *trp = calloc_or_fail(1, sizeof(*trp));
  LPP_NR_DL_PRS_ResourceSet_r16_t *set = calloc_or_fail(1, sizeof(*set));
  LPP_NR_DL_PRS_Resource_r16_t *resource = calloc_or_fail(1, sizeof(*resource));
  asn1cSeqAdd(&assistance.nr_DL_PRS_AssistanceDataList_r16.list, frequency);
  asn1cSeqAdd(&frequency->nr_DL_PRS_AssistanceDataPerFreq_r16.list, trp);
  asn1cSeqAdd(&trp->nr_DL_PRS_Info_r16.nr_DL_PRS_ResourceSetList_r16.list, set);
  asn1cSeqAdd(&set->dl_PRS_ResourceList_r16.list, resource);
  frequency->nr_DL_PRS_PositioningFrequencyLayer_r16.dl_PRS_ResourceBandwidth_r16 = 1;
  set->dl_PRS_Periodicity_and_ResourceSetSlotOffset_r16.present =
      LPP_NR_DL_PRS_Periodicity_and_ResourceSetSlotOffset_r16_PR_scs15_r16;
  asn1cCalloc(set->dl_PRS_Periodicity_and_ResourceSetSlotOffset_r16.choice.scs15_r16, period);
  period->present = LPP_NR_DL_PRS_Periodicity_and_ResourceSetSlotOffset_r16__scs15_r16_PR_n4_r16;
  resource->dl_PRS_CombSizeN_AndReOffset_r16.present = LPP_NR_DL_PRS_Resource_r16__dl_PRS_CombSizeN_AndReOffset_r16_PR_n2_r16;
  resource->dl_PRS_SequenceID_r16 = 42;
  DevAssert(lpp_nr_prs_assistance_to_configuration(&assistance, NR_PRS_SOURCE_POS_SIB, &configuration));
  DevAssert(configuration.num_targets == 1 && configuration.targets[0].period == 4 &&
            configuration.targets[0].resources[0].pdu.nid_prs == 42);
  period->choice.n4_r16 = 4;
  DevAssert(!lpp_nr_prs_assistance_to_configuration(&assistance, NR_PRS_SOURCE_POS_SIB, &configuration));
  period->choice.n4_r16 = 0;
  frequency->nr_DL_PRS_PositioningFrequencyLayer_r16.dl_PRS_SubcarrierSpacing_r16 = 1;
  DevAssert(!lpp_nr_prs_assistance_to_configuration(&assistance, NR_PRS_SOURCE_POS_SIB, &configuration));
  frequency->nr_DL_PRS_PositioningFrequencyLayer_r16.dl_PRS_SubcarrierSpacing_r16 = 0;
  resource->dl_PRS_ResourceSymbolOffset_r16 = 13;
  DevAssert(!lpp_nr_prs_assistance_to_configuration(&assistance, NR_PRS_SOURCE_POS_SIB, &configuration));
  resource->dl_PRS_ResourceSymbolOffset_r16 = 0;
  resource->dl_PRS_CombSizeN_AndReOffset_r16.choice.n2_r16 = 2;
  DevAssert(!lpp_nr_prs_assistance_to_configuration(&assistance, NR_PRS_SOURCE_POS_SIB, &configuration));
  resource->dl_PRS_CombSizeN_AndReOffset_r16.choice.n2_r16 = 0;
  set->dl_PRS_ResourceList_r16.list.count = 0;
  DevAssert(!lpp_nr_prs_assistance_to_configuration(&assistance, NR_PRS_SOURCE_POS_SIB, &configuration));
  set->dl_PRS_ResourceList_r16.list.count = 1;
  set->dl_PRS_Periodicity_and_ResourceSetSlotOffset_r16.choice.scs15_r16 = NULL;
  DevAssert(!lpp_nr_prs_assistance_to_configuration(&assistance, NR_PRS_SOURCE_POS_SIB, &configuration));
  set->dl_PRS_Periodicity_and_ResourceSetSlotOffset_r16.choice.scs15_r16 = period;
  ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_LPP_NR_DL_PRS_AssistanceData_r16, &assistance);
  logTerm();
  return 0;
}
