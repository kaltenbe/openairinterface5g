<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# LMF assistance delivery verification

Date: 2026-12-15

The delivery work is based on `a30f98c7de`. The original generation-based
verification in `doc/possib-layering-verification.md` remains historical.

The current-cell default is a local operating choice. TS 38.455 V17.11.0
§8.4.1.2 restricts the procedure to the indicated cells when the cell list is
present; §8.4.1.3 rejects missing Broadcast and start without assistance.
The procedure does not provide confirmation that a DU activated a broadcast.

- `nr-softmodem`, `nr-uesoftmodem`, and `tests` built with CMake/Ninja.
- The functional CTest set passed 111 tests; the expanded NRPPa control and
  dispatcher tests were rerun after further test-only changes.
- The `quick_physim` label ran 37 cases successfully. Full PHY testing remains
  necessary before release.
- The isolated benchmark set ran three cases successfully.
- A production-helper wire probe matched the previous PosSIB implementation's
  SIB1 and PosSIB bytes and activation state at four checkpoints.
- Runtime images were rebuilt with the pinned FlexRIC revision in an isolated
  Docker context. The existing `container_5g_rfsim_prs.xml` scenario was run
  against the rebuilt images. The UE reached `NR_RRC_CONNECTED`, received an
  IP address, and the scenario reported PRS distance checks at 50, 100, and
  150 m. Both modem logs ended with `Bye.`; no assertion or crash was reported.
- The implementation is organized into signed F1AP, DU, CU, and UE commits
  after the three prerequisite commits. The default `origin/develop`
  comparison reports merge commits inherited from the chosen base.

The RF-sim scenario exercises existing PRS operation, not LMF assistance
control. No existing sender was found that could exercise Assistance Information
Control against this scenario. Direct and split LMF-driven start, replacement,
stop, disconnect/reconnect, UE PosSIB decoding, and PRS activation therefore
remain unobserved end to end. Focused codec, task-mailbox, routing, F1/direct
DU, MAC, and UE configuration tests cover individual boundaries only.
