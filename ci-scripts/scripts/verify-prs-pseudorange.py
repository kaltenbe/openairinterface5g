#!/usr/bin/env python3
# SPDX-License-Identifier: LicenseRef-CSSL-1.0

"""Validate fresh PHY CSV observations against a controlled RFsim delay change."""

import argparse
import csv
import json
import math
import statistics


IDENTITY = ("stream_id", "clock_generation", "association_generation", "network_epoch_id",
            "ue_epoch_version", "tx_config_version", "sample_rate")


def select_records(rows, after, through, trp, resource, antenna, tail):
    selected = [r for r in rows
                if after < int(r["observation_id"]) <= through
                and int(r["trp_id"]) == trp
                and int(r["resource_id"]) == resource
                and int(r["antenna"]) == antenna]
    if len(selected) < tail:
        raise ValueError(f"need {tail} fresh records, found {len(selected)}")
    selected = selected[-tail:]
    ids = [int(r["observation_id"]) for r in selected]
    if any(b <= a for a, b in zip(ids, ids[1:])):
        raise ValueError("observation IDs are duplicated or out of order")
    if any(r["status"] != "VALID" or not r["pseudorange_m"] for r in selected):
        raise ValueError("selected interval contains invalid pseudoranges")
    if any(tuple(r[k] for k in IDENTITY) != tuple(selected[0][k] for k in IDENTITY) for r in selected):
        raise ValueError("selected interval spans different clocks or epoch configurations")
    if any(not math.isfinite(float(r["pseudorange_m"])) for r in selected):
        raise ValueError("selected interval contains non-finite pseudoranges")
    return selected


def verify(rows, args):
    current = select_records(rows, args.after_id, args.through_id, args.trp, args.resource, args.antenna, args.tail)
    observed = statistics.median(float(r["pseudorange_m"]) for r in current)
    rate = int(current[0]["sample_rate"])
    if rate <= 0:
        raise ValueError("invalid sample rate")
    if args.delay_samples is not None:
        if args.baseline_through_id is None or args.baseline_through_id > args.after_id:
            raise ValueError("delay validation requires a baseline interval ending before the stimulus")
        baseline = select_records(rows, args.baseline_after_id, args.baseline_through_id,
                                  args.trp, args.resource, args.antenna, args.tail)
        if tuple(current[0][k] for k in IDENTITY) != tuple(baseline[0][k] for k in IDENTITY):
            raise ValueError("baseline and current observations use different clocks or epochs")
        observed -= statistics.median(float(r["pseudorange_m"]) for r in baseline)
        expected = args.delay_samples * 299792458.0 / rate
    else:
        expected = args.expected_pseudorange_m
    tolerance = args.tolerance_samples * 299792458.0 / rate
    if not math.isfinite(expected) or not math.isfinite(tolerance) or tolerance < 0:
        raise ValueError("expected value and tolerance must be finite, with nonnegative tolerance")
    result = {"first_id": int(current[0]["observation_id"]), "last_id": int(current[-1]["observation_id"]),
              "observed_m": observed, "expected_m": expected, "tolerance_m": tolerance,
              "error_m": observed - expected}
    if abs(result["error_m"]) > tolerance:
        raise ValueError(json.dumps(result))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("csv")
    parser.add_argument("--after-id", type=int, required=True, help="last observation ID before the stimulus")
    parser.add_argument("--through-id", type=int, default=2**64 - 1, help="last ID before the next stimulus")
    parser.add_argument("--baseline-after-id", type=int, default=0)
    parser.add_argument("--baseline-through-id", type=int)
    parser.add_argument("--trp", type=int, default=0)
    parser.add_argument("--resource", type=int, default=0)
    parser.add_argument("--antenna", type=int, default=0)
    parser.add_argument("--tail", type=int, default=20, help="number of settled observations per interval")
    parser.add_argument("--tolerance-samples", type=float, default=1)
    expectation = parser.add_mutually_exclusive_group(required=True)
    expectation.add_argument("--delay-samples", type=float, help="path-delay change relative to baseline")
    expectation.add_argument("--expected-pseudorange-m", type=float)
    args = parser.parse_args()
    if args.tail < 1:
        parser.error("--tail must be positive")
    try:
        with open(args.csv, newline="", encoding="utf-8") as source:
            result = verify(list(csv.DictReader(source)), args)
    except (OSError, ValueError, KeyError) as error:
        parser.exit(1, f"PRS pseudorange validation failed: {error}\n")
    print(json.dumps(result))


if __name__ == "__main__":
    main()
