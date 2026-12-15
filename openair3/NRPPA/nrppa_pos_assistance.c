/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */
#include "nrppa_pos_assistance.h"

#include <stdlib.h>
#include <string.h>
#include "NRPPA_Assistance-Information.h"
#include "aper_decoder.h"
#include "aper_encoder.h"
#include "constraints.h"
#include "common/utils/oai_asn1.h"
#include "common/utils/utils.h"

bool nrppa_serialize_pos_assistance(const NRPPA_Assistance_Information_t *info, uint8_t **encoded, size_t *encoded_len)
{
  if (!encoded || !encoded_len)
    return false;
  *encoded = NULL;
  *encoded_len = 0;
  if (!info)
    return false;
  char error[256];
  size_t error_len = sizeof(error);
  if (asn_check_constraints(&asn_DEF_NRPPA_Assistance_Information, info, error, &error_len) != 0)
    return false;
  void *buffer = NULL;
  ssize_t size = aper_encode_to_new_buffer(&asn_DEF_NRPPA_Assistance_Information, NULL, info, &buffer);
  if (size <= 0) {
    free(buffer);
    return false;
  }
  *encoded = buffer;
  *encoded_len = size;
  return true;
}

bool nrppa_decode_pos_assistance(const uint8_t *encoded, size_t encoded_len, uint8_t **segment,
                                 size_t *segment_len, uint32_t *period_frames)
{
  if (!segment || !segment_len || !period_frames)
    return false;
  *segment = NULL;
  *segment_len = 0;
  *period_frames = 0;
  if (!encoded || !encoded_len)
    return false;
  NRPPA_Assistance_Information_t *info = NULL;
  asn_dec_rval_t result = aper_decode_complete(NULL, &asn_DEF_NRPPA_Assistance_Information,
                                                (void **)&info, encoded, encoded_len);
  bool ok = result.code == RC_OK && result.consumed == encoded_len && info && !info->iE_Extensions &&
            info->systemInformation.list.count == 1;
  if (ok) {
    SystemInformation__Member *system_info = info->systemInformation.list.array[0];
    ok = system_info && !system_info->iE_Extensions && system_info->broadcastPeriodicity >= NRPPA_BroadcastPeriodicity_ms80 &&
         system_info->broadcastPeriodicity <= NRPPA_BroadcastPeriodicity_ms5120 && system_info->posSIBs.list.count == 1;
    if (ok) {
      PosSIBs__Member *sib = system_info->posSIBs.list.array[0];
      ok = sib && sib->posSIB_Type == NRPPA_PosSIB_Type_posSibType6_1 && !sib->iE_Extensions &&
           !sib->assistanceInformationMetaData && !sib->broadcastPriority && sib->posSIB_Segments.list.count == 1;
      if (ok) {
        PosSIB_Segments__Member *part = sib->posSIB_Segments.list.array[0];
        ok = part && !part->iE_Extensions && part->assistanceDataSIBelement.buf && part->assistanceDataSIBelement.size;
        if (ok) {
          *segment_len = part->assistanceDataSIBelement.size;
          *segment = malloc(*segment_len);
          ok = *segment != NULL;
          if (ok) {
            memcpy(*segment, part->assistanceDataSIBelement.buf, *segment_len);
            *period_frames = 8u << system_info->broadcastPeriodicity;
          }
        }
      }
    }
  }
  ASN_STRUCT_FREE(asn_DEF_NRPPA_Assistance_Information, info);
  if (!ok) {
    free(*segment);
    *segment = NULL;
    *segment_len = 0;
  }
  return ok;
}
