This scenario retrieves TRP information and sends positioning assistance to CU
`0xe00` before starting the UE. It checks that the DU activates both PosSI entries
and the UE decodes both PosSIBs during system information acquisition. It then
requests UE location determination through the local LMF.

`AssistanceData.json` is a simulation fixture for reference TRP 1. Its zero
geographic origin, zero relative offsets, zero timing offsets, and 0 dBm PRS
power are explicit test inputs, not inferred deployment measurements. The LMF
uses the PRS configuration and cell identity retrieved from the gNB. The fixture
requests both posSibType6-1 and posSibType6-2 with `send: true`.

The LMF response checks cover HTTP 202 and `amf_transfer_initiated`. The scenario
also checks the gNB and UE logs for SI activation and reception before asking the
LMF for a location estimate.

Run the response validator regression tests with:

```sh
python3 ci-scripts/tests/nrppa-validation.py -v
```
