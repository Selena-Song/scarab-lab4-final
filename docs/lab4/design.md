# Final design and measurement definitions

The final parameter file selects one DCACHE periodic predictor and one MLC
PC-stride predictor. Both train online and submit through Scarab's existing
destination request queues, which use the normal memory request path.
Neither predictor reads traces ahead, replays recorded accesses, changes
branch prediction or inserts a cache line outside the normal timing path.

## DCACHE predictor

A 512-entry, four-way table stores full load-PC tags, the last 64-byte line
index and sixteen signed nonzero line deltas per entry. Same-line accesses
are ignored; magnitudes greater than 127 clear the history. After appending
a delta, a mismatch triggers a scan for the shortest repeated block of
length 1, 2, 4 or 8. A new detected pattern starts at confidence two;
correct predictions increase confidence up to seven. Four-way replacement
uses round-robin victim selection.

Predictions replay the most recent period. For example, observed lines
100, 101, 104, 105, 108 give deltas +1, +3, +1, +3. Replaying period two
predicts 109 then 112. Initial lookahead two and degree one request line
112. Lookahead is a number of predicted steps, not a fixed line distance.
Targets remain in the current 4 KB page. A 1,536-entry recent-request filter
is populated only after queue admission; rejected requests can be retried.

Feedback waits for at least 128 actual sends and 64 resolved native
useful-plus-unused outcomes. Accuracy below 0.4 reduces degree; accuracy
at least 0.8 with late/useful at least 0.2 extends lookahead up to 64;
otherwise high accuracy increases degree up to four. Degree zero still
learns and occasionally probes. Native framework counter resets rebase
the private feedback snapshot without resetting shared counters.

## MLC predictor and storage

The existing PC-stride implementation uses 512 entries, training threshold
two, degree four, distance parameter sixteen and start distance four.
Its original replacement policy is retained. The unused experimental LRU
switch was removed during submission cleanup. DCACHE and MLC predictions
run concurrently; the stock LLC stream predictor remains enabled.

The audited LP64 sizes are 40 B per period entry, 20,800 B for the period
engine, 12,296 B for its shared recent filter, 72 B per stride entry,
24 B for a stride instance and 24 B for its registry. Counting the
stock LLC stream state, shared request queues, framework controls,
per-cache-line prefetch bits, in-flight metadata and a conservative margin,
the final total is 229,949 B. The adapter enforces a 250,000 B cap, which is
below either common interpretation of the assignment's 256 KB limit.

## Reporting

The `scarab_b_metrics` switch controls a diagnostic observer. Its maps and
counters are never read by the predictors or used to decide memory timing.
They are simulator reporting data, separate from functional hardware state.

At each target cache level, H counts timely on-path first demand uses;
M counts on-path demand misses; U counts lines evicted before any demand
use; L counts the first demand match to an in-flight target prefetch when
that matching demand is on path. Off-path first matches/uses have separate
diagnostic counters. A line first matched off path is not counted again
as a new late event if another demand later merges. Late outcomes are
excluded from H and U. Resident or in-flight unresolved outcomes are
excluded from resolved-outcome ratios.

Coverage = H/(H+M), accuracy = H/(H+U), timeliness = H/(H+L).
A zero denominator produces an undefined ratio, reported as N/A.
The controller uses Scarab's native feedback counters, whose useful count
can include late outcomes, rather than these reporting definitions.

For historical full-suite reporting, weights are normalized within each
input. CPI = sum(w * cycles / measured_fetched_instructions), IPC = 1/CPI.
Event rates are summed with the same weights before computing ratios.
Cache misses are rates scaled to 10M instructions. Overall IPC improvement
is the geometric mean of the twenty per-input IPC ratios versus Golden
Cove. This code review does not rerun or re-score those historical runs.
