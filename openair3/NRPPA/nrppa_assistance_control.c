/* SPDX-License-Identifier: LicenseRef-CSSL-1.0 */
#include "nrppa_assistance_control.h"
#include "nrppa_pos_assistance.h"
#include "NRPPA_NRPPA-PDU.h"
#include "NRPPA_InitiatingMessage.h"
#include "NRPPA_ProtocolIE-Field.h"
#include "NRPPA_NG-RAN-CGI.h"
#include <stdlib.h>
#include <string.h>

void nrppa_free_assistance_control(nrppa_assistance_control_t *control)
{
  if (!control)
    return;
  free(control->cells);
  free(control->assistance);
  memset(control, 0, sizeof(*control));
}

bool nrppa_copy_assistance_control(const nrppa_assistance_control_t *source, nrppa_assistance_control_t *out)
{
  if (!source || !out || source == out)
    return false;
  memset(out, 0, sizeof(*out));
  if ((source->cell_count && !source->cells) || (source->assistance_len && !source->assistance) ||
      source->cell_count > SIZE_MAX / sizeof(*source->cells))
    return false;
  *out = *source;
  out->cells = NULL;
  out->assistance = NULL;
  if (source->cell_count) {
    out->cells = malloc(source->cell_count * sizeof(*out->cells));
    if (!out->cells)
      goto fail;
    memcpy(out->cells, source->cells, source->cell_count * sizeof(*out->cells));
  }
  if (source->assistance_len) {
    out->assistance = malloc(source->assistance_len);
    if (!out->assistance)
      goto fail;
    memcpy(out->assistance, source->assistance, source->assistance_len);
  }
  return true;
fail:
  nrppa_free_assistance_control(out);
  return false;
}

static bool valid_plmn(const uint8_t *p)
{
  return (p[0] & 15) <= 9 && (p[0] >> 4) <= 9 && (p[1] & 15) <= 9 &&
         ((p[1] >> 4) <= 9 || (p[1] >> 4) == 15) && (p[2] & 15) <= 9 && (p[2] >> 4) <= 9;
}

bool nrppa_parse_assistance_control(const NRPPA_NRPPA_PDU_t *pdu, nrppa_assistance_control_t *out)
{
  if (!out)
    return false;
  memset(out, 0, sizeof(*out));
  if (!pdu || pdu->present != NRPPA_NRPPA_PDU_PR_initiatingMessage || !pdu->choice.initiatingMessage)
    return false;
  const NRPPA_InitiatingMessage_t *msg = pdu->choice.initiatingMessage;
  if (msg->procedureCode != NRPPA_ProcedureCode_id_assistanceInformationControl ||
      msg->criticality != NRPPA_Criticality_reject || msg->nrppatransactionID < 0 || msg->nrppatransactionID > 32767 ||
      msg->value.present != NRPPA_InitiatingMessage__value_PR_AssistanceInformationControl)
    return false;
  out->transaction_id = msg->nrppatransactionID;
  const NRPPA_AssistanceInformationControl_t *control = &msg->value.choice.AssistanceInformationControl;
  if (control->protocolIEs.list.count < 0 ||
      (control->protocolIEs.list.count && !control->protocolIEs.list.array))
    goto fail;
  bool have_broadcast = false, have_assistance = false, have_cells = false;
  for (int i = 0; i < control->protocolIEs.list.count; i++) {
    const NRPPA_AssistanceInformationControl_IEs_t *ie = control->protocolIEs.list.array[i];
    if (!ie)
      goto fail;
    switch (ie->id) {
      case NRPPA_ProtocolIE_ID_id_Broadcast:
        if (have_broadcast || ie->criticality != NRPPA_Criticality_reject ||
            ie->value.present != NRPPA_AssistanceInformationControl_IEs__value_PR_Broadcast ||
            (ie->value.choice.Broadcast != NRPPA_Broadcast_start && ie->value.choice.Broadcast != NRPPA_Broadcast_stop))
          goto fail;
        have_broadcast = true;
        out->start = ie->value.choice.Broadcast == NRPPA_Broadcast_start;
        break;
      case NRPPA_ProtocolIE_ID_id_Assistance_Information:
        if (have_assistance || ie->criticality != NRPPA_Criticality_reject ||
            ie->value.present != NRPPA_AssistanceInformationControl_IEs__value_PR_Assistance_Information ||
            !nrppa_serialize_pos_assistance(&ie->value.choice.Assistance_Information, &out->assistance, &out->assistance_len))
          goto fail;
        have_assistance = true;
        break;
      case NRPPA_ProtocolIE_ID_id_PositioningBroadcastCells: {
        if (have_cells || ie->criticality != NRPPA_Criticality_reject ||
            ie->value.present != NRPPA_AssistanceInformationControl_IEs__value_PR_PositioningBroadcastCells)
          goto fail;
        have_cells = true;
        const NRPPA_PositioningBroadcastCells_t *cells = &ie->value.choice.PositioningBroadcastCells;
        if (cells->list.count < 1 || cells->list.count > 16384 || !cells->list.array)
          goto fail;
        out->cells = calloc(cells->list.count, sizeof(*out->cells));
        if (!out->cells)
          goto fail;
        out->cells_present = true;
        out->cell_count = cells->list.count;
        for (size_t j = 0; j < out->cell_count; j++) {
          const NRPPA_NG_RAN_CGI_t *cell = cells->list.array[j];
          if (!cell || cell->iE_Extensions || cell->pLMN_Identity.size != 3 || !cell->pLMN_Identity.buf ||
              !valid_plmn(cell->pLMN_Identity.buf) || cell->nG_RANcell.present != NRPPA_NG_RANCell_PR_nR_CellID)
            goto fail;
          const BIT_STRING_t *id = &cell->nG_RANcell.choice.nR_CellID;
          if (!id->buf || id->size != 5 || id->bits_unused != 4 || (id->buf[4] & 15))
            goto fail;
          memcpy(out->cells[j].plmn, cell->pLMN_Identity.buf, 3);
          uint64_t value = 0;
          for (int k = 0; k < 5; k++)
            value = (value << 8) | id->buf[k];
          out->cells[j].nr_cell_id = value >> 4;
        }
        break;
      }
      default:
        if (ie->criticality != NRPPA_Criticality_ignore)
          goto fail;
    }
  }
  if (!have_broadcast || (out->start && !have_assistance))
    goto fail;
  return true;
fail:
  nrppa_free_assistance_control(out);
  return false;
}
