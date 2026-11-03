# 2026-11-02 — a gap store through a parenthesised sequence receiver (latent divergence closed)

Iteration 527. Frontier: part (1) of the M2 `fixable` row
`test_array_pad_through_sequence_receiver` — a store whose receiver is a
parenthesised SEQUENCE (`(log << 1; a)[i] = v`) was not seen by the nil-gap
pre-pass, so `a` stayed `Array(Int64)` and the emitted store raised Crystal's
IndexError where Ruby pads with nils.

## Measurement

    $log = []
    def lg(x) = ($log << x; x)
    a = [1]
    (lg(:a); a)[3] = 5
    p a                          # Ruby: [1, nil, nil, 5]

Before the change the emitted program died with `IndexError`; the refusal path was
never involved (this is a silent divergence).

## Change

Three small pieces, all keyed on a new `cr_seq_local_read` (the local read a
parenthesised sequence's VALUE is):

1. `cr_scan_gap_arrays` looks through the sequence when it scans for the `[]=`
   store, so the local is widened to `Array(T?)`;
2. `cr_recv_gap_array` answers for such a receiver, so the store is emitted as
   `sp_arr_gap_store(<sequence>, i, v)` (the sequence is evaluated once);
3. `cr_gap_read_ok` accepts the sequence's value read (it is the store's array,
   never an element use).

## Result

The probe now prints `[1, nil, nil, 5]`, exactly CRuby. The emission manifest is
UNCHANGED (no corpus program emits the shape), so this closes a latent divergence.

KNOWN RESIDUAL: a DOUBLY parenthesised receiver (`((lg(:b1); lg(:b2); b))[4] = 6`)
still misses — the read-safety walk does not yet climb the extra statement layer —
so that shape keeps today's IndexError. The rest of the M2 row (a store through an
IVAR behind a sequence) needs the nilable-ivar gap model and stays parked.

Gate green (`JOBS=12`). Counts unchanged: **PASS 1,471**, DIFF **86**, BUILDFAIL
**317**, REFUSED **7,283**.
