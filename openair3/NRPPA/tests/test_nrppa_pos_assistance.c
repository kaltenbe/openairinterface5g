/*
 * SPDX-License-Identifier: LicenseRef-CSSL-1.0
 */
#include <assert.h>
#include <stdlib.h>
#include <string.h>
#include "openair3/NRPPA/nrppa_pos_assistance.h"
#include "NRPPA_Assistance-Information.h"
#include "aper_decoder.h"
#include "aper_encoder.h"

/* Build an LMF-like value solely for codec tests. */
static bool fixture(const uint8_t *payload, size_t length, uint32_t period, uint8_t **wire, size_t *wire_len)
{
  if (!wire || !wire_len)
    return false;
  *wire = NULL;
  *wire_len = 0;
  if (!payload || !length || period < 8 || period > 512 || (period & (period - 1)))
    return false;
  NRPPA_Assistance_Information_t info = {0};
  SystemInformation__Member *system = calloc(1, sizeof(*system));
  PosSIBs__Member *sib = calloc(1, sizeof(*sib));
  PosSIB_Segments__Member *part = calloc(1, sizeof(*part));
  assert(system && sib && part);
  while (period > 8) {
    system->broadcastPeriodicity++;
    period /= 2;
  }
  sib->posSIB_Type = NRPPA_PosSIB_Type_posSibType6_1;
  assert(asn_sequence_add(&info.systemInformation.list, system) == 0);
  assert(asn_sequence_add(&system->posSIBs.list, sib) == 0);
  assert(asn_sequence_add(&sib->posSIB_Segments.list, part) == 0);
  assert(OCTET_STRING_fromBuf(&part->assistanceDataSIBelement, (const char *)payload, length) == 0);
  bool ok = nrppa_serialize_pos_assistance(&info, wire, wire_len);
  ASN_STRUCT_FREE_CONTENTS_ONLY(asn_DEF_NRPPA_Assistance_Information, &info);
  return ok;
}

static void reject_container(const NRPPA_Assistance_Information_t *info)
{
  void *wire = NULL;
  ssize_t length = aper_encode_to_new_buffer(&asn_DEF_NRPPA_Assistance_Information, NULL, info, &wire);
  assert(length > 0);
  uint8_t *segment = (void *)1;
  size_t segment_len = 123;
  uint32_t period = 123;
  assert(!nrppa_decode_pos_assistance(wire, length, &segment, &segment_len, &period));
  assert(!segment && !segment_len && !period);
  free(wire);
}

static void test_unsupported_containers(void)
{
  const uint8_t payload[] = {0x42};
  uint8_t *wire = NULL;
  size_t length = 0;
  assert(fixture(payload, sizeof(payload), 16, &wire, &length));
  NRPPA_Assistance_Information_t *info = NULL;
  asn_dec_rval_t dec = aper_decode_complete(NULL, &asn_DEF_NRPPA_Assistance_Information, (void **)&info, wire, length);
  assert(dec.code == RC_OK);
  free(wire);
  SystemInformation__Member *system = info->systemInformation.list.array[0];
  PosSIBs__Member *sib = system->posSIBs.list.array[0];
  PosSIB_Segments__Member *part = sib->posSIB_Segments.list.array[0];
  /* Valid ASN.1 outside the supported one-entry, unsegmented subset. */
  assert(asn_sequence_add(&info->systemInformation.list, system) == 0);
  reject_container(info);
  asn_sequence_del(&info->systemInformation.list, 1, 0);
  assert(asn_sequence_add(&system->posSIBs.list, sib) == 0);
  reject_container(info);
  asn_sequence_del(&system->posSIBs.list, 1, 0);
  assert(asn_sequence_add(&sib->posSIB_Segments.list, part) == 0);
  reject_container(info);
  asn_sequence_del(&sib->posSIB_Segments.list, 1, 0);
  sib->broadcastPriority = calloc(1, sizeof(*sib->broadcastPriority));
  assert(sib->broadcastPriority);
  *sib->broadcastPriority = 1;
  uint8_t *serialized = NULL;
  size_t serialized_len = 0;
  assert(nrppa_serialize_pos_assistance(info, &serialized, &serialized_len));
  NRPPA_Assistance_Information_t *copy = NULL;
  asn_dec_rval_t result = aper_decode_complete(NULL, &asn_DEF_NRPPA_Assistance_Information,
                                                (void **)&copy, serialized, serialized_len);
  assert(result.code == RC_OK && result.consumed == serialized_len);
  assert(copy->systemInformation.list.array[0]->posSIBs.list.array[0]->broadcastPriority);
  assert(*copy->systemInformation.list.array[0]->posSIBs.list.array[0]->broadcastPriority == 1);
  reject_container(info);
  free(serialized);
  ASN_STRUCT_FREE(asn_DEF_NRPPA_Assistance_Information, copy);
  free(sib->broadcastPriority);
  sib->broadcastPriority = NULL;
  sib->posSIB_Type = NRPPA_PosSIB_Type_posSibType6_1 - 1;
  reject_container(info);
  ASN_STRUCT_FREE(asn_DEF_NRPPA_Assistance_Information, info);
}

int main(void)
{
  const uint8_t original[] = {0x15, 0x43, 0x00, 0xf0, 0x7f};
  for (uint32_t period = 8; period <= 512; period *= 2) {
    uint8_t *encoded = NULL, *decoded = NULL;
    size_t encoded_len = 0, decoded_len = 0;
    uint32_t decoded_period = 0;
    assert(fixture(original, sizeof(original), period, &encoded, &encoded_len));
    NRPPA_Assistance_Information_t *independent = NULL;
    asn_dec_rval_t r = aper_decode_complete(NULL, &asn_DEF_NRPPA_Assistance_Information,
                                            (void **)&independent, encoded, encoded_len);
    assert(r.code == RC_OK && r.consumed == encoded_len);
    assert(independent->systemInformation.list.count == 1);
    SystemInformation__Member *system = independent->systemInformation.list.array[0];
    assert(system->posSIBs.list.count == 1);
    PosSIBs__Member *sib = system->posSIBs.list.array[0];
    assert(sib->posSIB_Type == NRPPA_PosSIB_Type_posSibType6_1 && sib->posSIB_Segments.list.count == 1);
    assert(sib->posSIB_Segments.list.array[0]->assistanceDataSIBelement.size == sizeof(original));
    assert(!memcmp(sib->posSIB_Segments.list.array[0]->assistanceDataSIBelement.buf, original, sizeof(original)));
    ASN_STRUCT_FREE(asn_DEF_NRPPA_Assistance_Information, independent);
    assert(nrppa_decode_pos_assistance(encoded, encoded_len, &decoded, &decoded_len, &decoded_period));
    assert(decoded_period == period && decoded_len == sizeof(original));
    assert(!memcmp(decoded, original, sizeof(original)));
    free(decoded);
    assert(!nrppa_decode_pos_assistance(encoded, encoded_len - 1, &decoded, &decoded_len, &decoded_period));
    free(encoded);
  }
  uint8_t *encoded = NULL;
  size_t encoded_len = 0;
  assert(!fixture(original, sizeof(original), 15, &encoded, &encoded_len));
  assert(!encoded && !encoded_len);
  assert(!fixture(NULL, 1, 16, &encoded, &encoded_len));
  assert(!fixture(original, 0, 16, &encoded, &encoded_len));
  assert(!fixture(original, sizeof(original), 16, NULL, &encoded_len));
  uint8_t *segment = (void *)1;
  size_t segment_len = 123;
  uint32_t period = 123;
  assert(!nrppa_decode_pos_assistance(NULL, 0, &segment, &segment_len, &period));
  assert(!segment && !segment_len && !period);
  test_unsupported_containers();
  return 0;
}
