#!/bin/bash
# SPDX-License-Identifier: MIT

set -euo pipefail

if [[ $# -ne 3 || ( "$1" != "assistance" && "$1" != "location" ) ]]; then
    echo "Usage: $0 {assistance|location} <path-to-validate_nrppa.py> <path-to-InputData.json>" >&2
    exit 1
fi

PHASE="$1"
VALIDATE_SCRIPT="$2"
SCRIPT_DIR="$(dirname "${VALIDATE_SCRIPT}")"
INPUT_JSON="$3"

LMF_URL="http://127.0.0.1:8080/nlmf-loc/v1"

GNB_CONTAINER="rfsim5g-oai-gnb"
UE_CONTAINER="rfsim5g-oai-nr-ue"
LMF_CONTAINER="oai-lmf"

GNB_LOG_FILE="${SCRIPT_DIR}/gnb_pos_logs.txt"
LMF_LOG_FILE="${SCRIPT_DIR}/oai_lmf_logs.txt"

if [[ ! -f "${VALIDATE_SCRIPT}" || ! -f "${INPUT_JSON}" ]]; then
    echo "ERROR: Missing validator or input payload (${VALIDATE_SCRIPT}, ${INPUT_JSON})" >&2
    exit 1
fi

command -v curl  >/dev/null 2>&1 || { echo "ERROR: curl is required."  >&2; exit 1; }
command -v docker >/dev/null 2>&1 || { echo "ERROR: docker is required." >&2; exit 1; }
command -v python3 >/dev/null 2>&1 || { echo "ERROR: python3 is required." >&2; exit 1; }

wait_for_log() {
    local container="$1" logfile="$2"
    shift 2
    local deadline=$((SECONDS + 45))
    until (( SECONDS >= deadline )); do
        docker logs "${container}" > "${logfile}" 2>&1
        local found=true
        for marker in "$@"; do
            if ! grep -Fq -- "${marker}" "${logfile}"; then
                found=false
            fi
        done
        if ${found}; then
            return 0
        fi
        sleep 1
    done
    echo "ERROR: ${container} did not log all expected events: $*" >&2
    return 1
}

if [[ "${PHASE}" == "assistance" ]]; then
    wait_for_log "${GNB_CONTAINER}" "${GNB_LOG_FILE}" "Received NGSetupResponse from AMF"
    echo "=== Retrieving TRP information from LMF ==="
    # A dry-run stop discovers TRPs without sending Assistance Information Control to the CU.
    HTTP_STATUS=$(curl --http2-prior-knowledge \
        -sS \
        -o "${SCRIPT_DIR}/trp_response.json" \
        -w "%{http_code}" \
        -H "Content-Type: application/json" \
        -d '{"action":"stop","send":false,"collect_trps":true,"target_gnb_ids":[3584]}' \
        --connect-timeout 30 --max-time 60 \
        -X POST "${LMF_URL}/assistance-information-control")
    if [[ "${HTTP_STATUS}" != 200 ]]; then
        echo "ERROR: TRP retrieval returned HTTP ${HTTP_STATUS}"
        cat "${SCRIPT_DIR}/trp_response.json"
        exit 1
    fi
    docker logs "${GNB_CONTAINER}" > "${SCRIPT_DIR}/gnb_trp_logs.txt" 2>&1
    docker logs "${LMF_CONTAINER}" > "${SCRIPT_DIR}/lmf_trp_logs.txt" 2>&1
    python3 "${VALIDATE_SCRIPT}" --trp-response "${SCRIPT_DIR}/trp_response.json" \
        --lmf-log "${SCRIPT_DIR}/lmf_trp_logs.txt" --gnb-log "${SCRIPT_DIR}/gnb_trp_logs.txt"

    echo "=== Sending assistance information from LMF to CU ==="
    # Explicit simulation inputs for a single reference TRP; no geographic conversion is inferred.
    HTTP_STATUS=$(curl --http2-prior-knowledge \
        -sS \
        -o "${SCRIPT_DIR}/assistance_response.json" \
        -w "%{http_code}" \
        -H "Content-Type: application/json" \
        -d "@${SCRIPT_DIR}/AssistanceData.json" \
        --connect-timeout 30 --max-time 60 \
        -X POST "${LMF_URL}/assistance-information-control")
    if [[ "${HTTP_STATUS}" != 202 ]]; then
        echo "ERROR: Assistance information transfer returned HTTP ${HTTP_STATUS}"
        cat "${SCRIPT_DIR}/assistance_response.json"
        exit 1
    fi
    python3 "${VALIDATE_SCRIPT}" --assistance-response "${SCRIPT_DIR}/assistance_response.json"

    wait_for_log "${GNB_CONTAINER}" "${GNB_LOG_FILE}" \
        "Activated PosSI entry 1 (6-1: yes, 6-2: no)" "Activated PosSI entry 2 (6-1: no, 6-2: yes)"
    echo "SUCCESS: The gNB activated both positioning SI entries."
    exit 0
fi

wait_for_log "${UE_CONTAINER}" "${SCRIPT_DIR}/ue_pos_logs.txt" \
    "PosSIB 6-1 acquired PRS assistance" "PosSIB 6-2 acquired TRP location assistance"
echo "SUCCESS: The UE decoded PRS and TRP location assistance."

echo "=== Sending location determination request to LMF ==="
HTTP_STATUS=$(curl --http2-prior-knowledge \
    -sS \
    -o "${SCRIPT_DIR}/lmf_response.json" \
    -w "%{http_code}" \
    -H "Content-Type: application/json" \
    -d "@${INPUT_JSON}" \
    --connect-timeout 30 --max-time 60 \
    -X POST "${LMF_URL}/determine-location")
if [[ ! "${HTTP_STATUS}" =~ ^2[0-9][0-9]$ ]]; then
    echo "ERROR: Location determination returned HTTP ${HTTP_STATUS}"
    cat "${SCRIPT_DIR}/lmf_response.json"
    exit 1
fi

# Give the containers a moment to finish logging the exchange
sleep 2

echo "=== Collecting docker logs ==="
docker logs "${GNB_CONTAINER}" > "${GNB_LOG_FILE}" 2>&1
echo "Saved gNB logs to ${GNB_LOG_FILE}"

docker logs "${LMF_CONTAINER}" > "${LMF_LOG_FILE}" 2>&1
echo "Saved LMF logs to ${LMF_LOG_FILE}"

echo "=== Running K1 validation ==="
python3 "${VALIDATE_SCRIPT}" --lmf-log "${LMF_LOG_FILE}" --gnb-log "${GNB_LOG_FILE}"
