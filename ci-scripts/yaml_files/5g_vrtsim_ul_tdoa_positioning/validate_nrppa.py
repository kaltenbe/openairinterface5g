import re
import sys
import argparse
import json
from pathlib import Path


def validate_assistance_information(response_path):
    response = json.loads(Path(response_path).read_text())
    if response.get("action") != "start" or response.get("state") != "amf_transfer_initiated":
        raise ValueError(f"Assistance transfer was not accepted: {response}")
    transfers = response.get("transfers", [])
    if len(transfers) != 1 or transfers[0].get("gnb_id") != 0xe00:
        raise ValueError(f"Expected assistance transfer to gNB 0xe00: {transfers}")
    transfer = transfers[0]
    if transfer.get("state") != "amf_transfer_initiated" or not bytes.fromhex(transfer.get("nrppa_hex", "")):
        raise ValueError(f"Assistance transfer failed or has no NRPPa PDU: {transfer}")
    sibs = response.get("pos_sibs", [])
    if len(sibs) != 2 or {sib.get("type") for sib in sibs} != {"posSibType6-1", "posSibType6-2"}:
        raise ValueError(f"Expected both positioning SIBs: {sibs}")
    for sib in sibs:
        if not bytes.fromhex(sib.get("payload_hex", "")) or not bytes.fromhex(sib.get("wrapped_hex", "")):
            raise ValueError(f"Positioning SIB has no encoded payload or wrapper: {sib}")
    print("SUCCESS: AMF accepted assistance transfer for gNB 0xe00 with posSibType6-1 and posSibType6-2.")


def validate_trp_information(response_path, lmf_path, gnb_path):
    response = json.loads(Path(response_path).read_text())
    if response.get("action") != "stop" or response.get("state") != "encoded":
        raise ValueError(f"Unexpected TRP discovery response: {response}")
    transfers = response.get("transfers", [])
    if len(transfers) != 1 or transfers[0].get("gnb_id") != 0xe00:
        raise ValueError(f"Expected one transfer for gNB 0xe00: {transfers}")
    transfer = transfers[0]
    if transfer.get("state") != "encoded" or not bytes.fromhex(transfer.get("nrppa_hex", "")):
        raise ValueError(f"Expected an encoded dry-run PDU: {transfer}")
    if response.get("pos_sibs") != []:
        raise ValueError("Dry-run stop unexpectedly generated positioning SIBs")

    lmf_log = Path(lmf_path).read_text()
    gnb_log = Path(gnb_path).read_text()
    if "Received determine_location_post Request" in lmf_log:
        raise ValueError("Location determination started before TRP validation")
    for marker in ("TRP information request", "trp information received"):
        if marker not in lmf_log:
            raise ValueError(f"Missing LMF discovery event: {marker}")
    for marker in ("Processing Received TRP Information Request", "Received TRP Information Response info from RRC"):
        if marker not in gnb_log:
            raise ValueError(f"Missing gNB discovery event: {marker}")
    records = re.findall(r"trp information: updating gnbId: (0x[0-9a-fA-F]+) trpId: (\d+) PRS sets: (\d+)", lmf_log)
    actual = [(int(gnb, 16), int(trp)) for gnb, trp, _ in records]
    expected = {(0xe00, trp) for trp in range(1, 9)}
    if len(actual) != len(expected) or set(actual) != expected:
        raise ValueError(f"Expected TRPs 1..8 exactly once for gNB 0xe00, received {actual}")
    print("SUCCESS: Retrieved all 8 TRPs for gNB 0xe00 before location determination; control PDU remains unsent.")

def extract_lmf_k1(filepath):
    """
    Parses the OAI LMF log for K1 values.
    Matches lines like: measurement: gnbId: 0xe00, trpId: 1 insert key k1 = 492592
    """
    lmf_k1_map = {}
    lmf_regex = re.compile(r"measurement: gnbId:.*?, trpId: (\d+) insert key k1 = (\d+)")

    try:
        with open(filepath, 'r') as file:
            for line in file:
                match = lmf_regex.search(line)
                if match:
                    trp_id = int(match.group(1))
                    k1_val = int(match.group(2))
                    lmf_k1_map[trp_id] = k1_val
    except FileNotFoundError:
        print(f"Error: Could not find LMF log file at {filepath}")
        sys.exit(1)

    return lmf_k1_map

def extract_gnb_k1(filepath):
    """
    Parses the gNB log for K1 values.
    Matches lines like: [NR_MAC] TRP 1, ToA  81, mu 1, k value 492592
    """
    gnb_k1_map = {}
    gnb_regex = re.compile(r"TRP (\d+),.*?k value (\d+)")

    try:
        with open(filepath, 'r') as file:
            for line in file:
                match = gnb_regex.search(line)
                if match:
                    # Extract the index directly (no longer adding +1)
                    trp_id = int(match.group(1))
                    k1_val = int(match.group(2))
                    gnb_k1_map[trp_id] = k1_val
    except FileNotFoundError:
        print(f"Error: Could not find gNB log file at {filepath}")
        sys.exit(1)

    return gnb_k1_map

def main():
    parser = argparse.ArgumentParser(description="Compare K1 values between LMF and gNB logs.")
    parser.add_argument("--lmf-log", help="Path to the OAI LMF log file")
    parser.add_argument("--gnb-log", help="Path to the gNB MAC log file")
    parser.add_argument("--trp-response", help="Validate TRP discovery only, using the dry-run HTTP response")
    parser.add_argument("--assistance-response", help="Validate the assistance transfer HTTP response only")
    args = parser.parse_args()

    if args.assistance_response:
        try:
            validate_assistance_information(args.assistance_response)
        except (OSError, ValueError, TypeError, KeyError) as error:
            print(f"FAIL: Assistance information validation: {error}")
            sys.exit(1)
        return
    if not args.lmf_log or not args.gnb_log:
        parser.error("--lmf-log and --gnb-log are required for TRP or K1 validation")

    if args.trp_response:
        try:
            validate_trp_information(args.trp_response, args.lmf_log, args.gnb_log)
        except (OSError, ValueError, TypeError, KeyError) as error:
            print(f"FAIL: TRP information validation: {error}")
            sys.exit(1)
        return

    print("--- Extracting K1 Values ---")
    lmf_data = extract_lmf_k1(args.lmf_log)
    gnb_data = extract_gnb_k1(args.gnb_log)

    if not lmf_data:
        print("FAIL: No K1 values found in LMF logs.")
        sys.exit(1)
    if not gnb_data:
        print("FAIL: No K1 values found in gNB logs.")
        sys.exit(1)

    print(f"Found {len(lmf_data)} TRP records in LMF log.")
    print(f"Found {len(gnb_data)} TRP records in gNB log.")

    print("\n--- Comparing K1 Values per TRP ---")

    all_passed = True
    # Ensure we test all TRPs found in either file to catch missing entries
    all_trps = sorted(set(lmf_data.keys()).union(set(gnb_data.keys())))

    for trp in all_trps:
        lmf_val = lmf_data.get(trp)
        gnb_val = gnb_data.get(trp)

        if lmf_val is None:
            print(f"[FAIL] TRP {trp}: Missing in LMF logs (gNB K1 = {gnb_val})")
            all_passed = False
        elif gnb_val is None:
            print(f"[FAIL] TRP {trp}: Missing in gNB logs (LMF K1 = {lmf_val})")
            all_passed = False
        elif lmf_val == gnb_val:
            print(f"[PASS] TRP {trp}: MATCH (K1 = {lmf_val})")
        else:
            print(f"[FAIL] TRP {trp}: MISMATCH (LMF K1 = {lmf_val} | gNB K1 = {gnb_val})")
            all_passed = False

    print("\n--- Summary ---")
    if all_passed:
        print("SUCCESS: All K1 values match across components.")
        sys.exit(0)
    else:
        print("FAILURE: K1 value mismatches or missing data detected.")
        sys.exit(1)

if __name__ == "__main__":
    main()
