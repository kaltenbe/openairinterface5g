<!-- SPDX-License-Identifier: CC-BY-4.0 -->

# UE PHY PRS pseudorange measurements

The UE can retain and export timestamped PRS observations and raw terrestrial
pseudoranges. This interface is for controlled experiments with synchronized
transmitters and a supplied frame association. It does not discover transmitter
epochs or estimate the UE clock bias. The existing PRS channel estimation,
interpolation, peak detector and ToA precision are unchanged.

For the first PRS symbol's useful-symbol start, the observable is

```
arrival_sample = compensated_symbol_reference_sample + residual_toa_samples
pseudorange = c * (ue_clock(arrival_sample) - configured_transmit_time)
```

The receiver's intentional early FFT window has phase compensation. Its offset
is included when reconstructing the compensated reference; it must not be added
again to the exported arrival sample. The estimator combines the resource's
symbols, so the first-symbol convention labels that combined observation.

## Minimal log-only path

The scalar observable is independent of the measurement history and exporter.
Enable its `LOG_I` output with `--prs-tx-epoch FRAME:TIME_NS`. This declares the
transmit time of the frame corresponding to UE extended `FRAME`, in nanoseconds.
All synchronized TRPs share that epoch. The UE clock is its normalized radio
sample counter divided by the sample rate; its arbitrary offset remains in the
raw pseudorange. No epoch file or export option is needed for this path.

The PHY can also set `UE->prs_epoch` directly, including a nonzero UE sample/time
anchor, as done in `nr_prssim -q`. The calculation in `nr_prs_pseudorange.c` uses
the unchanged signed ToA and the actual sample-to-buffer mapping, returning NaN
when the epoch or contributing samples are unavailable. The last scalar result
is held in `prs_meas_t.pseudorange_m`. Reacquisition invalidates the configured
scalar epoch; the complete-record path additionally tracks clock generations.

## Timing and validity

Receive jobs carry two immutable buffer-to-sample anchors: the first symbol
already read, and the samples obtained in the current read. Every PRS FFT window
must be covered by contiguous samples from the same clock generation. Frame-end
read-size corrections move this mapping without changing the radio clock.
Missing coverage invalidates the observation.

A discontinuous read timestamp starts a new clock generation. Initial acquisition
and each later resynchronization increment the frame-association generation;
resynchronization preserves the radio clock when the sample counter remains
continuous, but requires a new configured frame association. The PHY APIs can
supply new epoch configurations; the startup file is read once.

The frame and slot in each observation are extended receive-frame coordinates.
Transmit occurrence IDs use the configured extended-frame association, resource
period and offsets, and repetition index. Residual-delay limits apply to the
estimator output in samples, independently of the arbitrary UE epoch bias.

A valid zero-delay detection is distinct from `NO_DETECTION`. Unknown RX timing,
missing TX epochs, stale frame association, clock discontinuity and residuals
outside the configured window suppress numeric pseudorange output. FD-UE and
NTN timestamped pseudoranges are unsupported. The implementation assumes the
radio backend returns contiguous samples with a timestamp for the first sample.

The ToA is a strongest-peak estimate, with the existing signed circular-delay
representation. The default IDFT oversampling factor is one. Multipath, clock
bias/drift, and RF/cable/filter delays remain in the measurement; no uplink timing
advance or position-derived correction is applied.

## PHY API

`openair1/PHY/NR_UE_ESTIMATION/nr_prs_measurements.h` provides observation
construction, pure pseudorange formation, epoch setters, and bounded history
snapshots. The UE owns one measurement context, shared by every configured TRP.
Configuration and complete-record publication are protected by a short mutex.
The producer performs no file I/O. History retains 256 complete records; IDs and
an overwrite counter expose missing records to consumers.

`nr_prs_measurements_reset()` invalidates the configured epochs while preserving
history and observation IDs. Records retain their clock generation and epoch
versions. Consumers must select fresh IDs, rather than a maximum from the legacy
ToA history.

## Optional CSV export

Pass these options to the time-domain `nr-uesoftmodem`:

```
--prs-measurements-config /path/to/epochs.conf
--prs-measurements-output /path/to/observations
```

The output is `/path/to/observations.ueN.csv`, where `N` is the UE instance ID.
An existing output file is not overwritten. A separate consumer thread writes
records. Export is disabled by default; exporting without an epoch file is useful
for inspecting observations whose pseudoranges are explicitly invalid.

The configuration is whitespace-separated, with one record per line. Blank lines
and lines beginning with `#` are ignored. Times are integer nanoseconds; sample
coordinates and extended frame numbers are 64-bit integers.

```
ue GENERATION VERSION SAMPLE TIME_NS
trp ID NETWORK_EPOCH_ID VERSION CLOCK_GENERATION ASSOCIATION_GENERATION TIME_NS TX_FRAME RX_FRAME FIRST_RX_FRAME LAST_RX_FRAME MAX_RESIDUAL_SAMPLES
```

`ue` maps `SAMPLE` on the normalized UE radio sample clock to `TIME_NS`. The epoch
is arbitrary, and changing it shifts every raw pseudorange by the corresponding
common clock bias. `trp` maps the beginning of `TX_FRAME` to `TIME_NS`; the receiver
frame `RX_FRAME` corresponds to that transmit frame. The bounds limit which
extended receive frames can use the association. A normal initial continuous
stream uses clock generation 1 and association generation 1.

For example, the following declares an experiment's supplied association between
UE extended frame 1024 and transmitter frame 0:

```
ue 1 1 0 0
trp 0 1 1 1 1 0 0 1024 1024 1000000 64
```

This is an illustrative association, not an automatically valid setting for a
live gNB. Supply the actual experiment's epochs and frame relationship. Configure
every TRP on the same network epoch and the same UE clock mapping. For multiple
UE instances the startup configuration is shared; per-instance clock mappings
can instead be set through the PHY API.

CSV records include identities, generations and versions, extended frame/slot,
reference symbol and span, occurrence/repetition, sample rate, reference and
arrival sample coordinates, residual ToA, TX/RX times, status, quality fields and
the history overwrite counter. Invalid records have an empty pseudorange field.
Integer nanoseconds and fractional nanoseconds are exported separately to retain
precision at large epochs.

## Verification

Configure directly with CMake and enable physim registration:

```bash
cmake -S . -B build -GNinja -DENABLE_PHYSIM_TESTS=ON
cmake --build build --target nr_prssim nr_prs_measurements_test nr-uesoftmodem nr-softmodem
ctest --test-dir build -R '^(nr_prs_measurements|physim\.5g\.nr_prssim\.)' --output-on-failure
```

The focused test exercises large sample counters, CP lengths, pre-read symbols,
missing frame-tail coverage, discontinuities, SFN wrap, epoch offsets, signed
residuals, occurrence validation and concurrent history snapshots. `nr_prssim -q`
checks the new observations against the unchanged legacy ToA and known injected
path delays through the production FEP and estimator. `-w64` additionally moves
the receive window, yielding negative residuals while preserving pseudorange.

Use a controlled RFsim experiment to validate the production receive loop and
fresh CSV records after increasing/decreasing propagation delay. Allow timing
tracking to settle and compare observations by occurrence and generation. The
legacy maximum-over-history distance helper does not validate pseudorange.

The export validator selects fresh IDs and checks the final settled observations
of each interval. For example, if ID 200 precedes a delay increase of 15 samples
and ID 400 precedes the next stimulus:

```bash
python3 ci-scripts/scripts/verify-prs-pseudorange.py observations.ue0.csv \
  --baseline-through-id 200 --after-id 200 --through-id 400 --delay-samples 15
```

The validator rejects invalid measurements and comparisons spanning different
clock generations or epoch configurations. Its default tolerance is one sample.
