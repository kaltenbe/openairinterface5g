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

void nrppa_free_pos_assistance(nrppa_pos_assistance_t *assistance)
{
  for (int i = 0; i < assistance->count; i++)
    for (int type = 0; type < NRPPA_POS_SIB_COUNT; type++)
      free(assistance->si[i].sib[type].data);
  *assistance = (nrppa_pos_assistance_t){0};
}

static bool decode_pos_si(const SystemInformation__Member *info, nrppa_pos_si_t *si, unsigned *seen)
{
  if (!info || info->iE_Extensions || info->broadcastPeriodicity < NRPPA_BroadcastPeriodicity_ms80
      || info->broadcastPeriodicity > NRPPA_BroadcastPeriodicity_ms5120 || info->posSIBs.list.count < 1
      || info->posSIBs.list.count > NRPPA_POS_SIB_COUNT)
    return false;

  si->period_frames = 8u << info->broadcastPeriodicity;
  for (int i = 0; i < info->posSIBs.list.count; i++) {
    const PosSIBs__Member *sib = info->posSIBs.list.array[i];
    if (!sib || sib->iE_Extensions || sib->assistanceInformationMetaData || sib->broadcastPriority
        || sib->posSIB_Segments.list.count != 1)
      return false;
    int type;
    switch (sib->posSIB_Type) {
      case NRPPA_PosSIB_Type_posSibType6_1:
        type = NRPPA_POS_SIB_6_1;
        break;
      case NRPPA_PosSIB_Type_posSibType6_2:
        type = NRPPA_POS_SIB_6_2;
        break;
      default:
        return false;
    }
    if (*seen & (1u << type))
      return false;
    const PosSIB_Segments__Member *part = sib->posSIB_Segments.list.array[0];
    if (!part || part->iE_Extensions || !part->assistanceDataSIBelement.buf || !part->assistanceDataSIBelement.size)
      return false;
    nrppa_pos_sib_segment_t *segment = &si->sib[type];
    segment->len = part->assistanceDataSIBelement.size;
    segment->data = malloc(segment->len);
    if (!segment->data)
      return false;
    memcpy(segment->data, part->assistanceDataSIBelement.buf, segment->len);
    *seen |= 1u << type;
  }
  return true;
}

bool nrppa_decode_pos_assistance(const uint8_t *encoded, size_t encoded_len, nrppa_pos_assistance_t *out)
{
  if (!out)
    return false;
  *out = (nrppa_pos_assistance_t){0};
  if (!encoded || !encoded_len)
    return false;

  NRPPA_Assistance_Information_t *info = NULL;
  asn_dec_rval_t result = aper_decode_complete(NULL, &asn_DEF_NRPPA_Assistance_Information,
                                                (void **)&info, encoded, encoded_len);
  bool ok = result.code == RC_OK && result.consumed == encoded_len && info && !info->iE_Extensions
            && info->systemInformation.list.count > 0 && info->systemInformation.list.count <= NRPPA_POS_SIB_COUNT;
  unsigned seen = 0;
  if (ok) {
    out->count = info->systemInformation.list.count;
    for (int i = 0; ok && i < out->count; i++)
      ok = decode_pos_si(info->systemInformation.list.array[i], &out->si[i], &seen);
  }
  ASN_STRUCT_FREE(asn_DEF_NRPPA_Assistance_Information, info);
  if (!ok)
    nrppa_free_pos_assistance(out);
  return ok;
}
