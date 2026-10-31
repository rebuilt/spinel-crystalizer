# Iteration 377: Hash#min_by/#max_by/#find probed and reverted (no source change)

## Hypothesis

The analyzer lowers Ruby's `h.min_by { |k, v| … }` / `max_by` / `find` / `detect`
to a synthesized `__enum_min_by__N` helper call whose first argument is the hash
and whose block yields `|k, v|`. Ruby answers the winning **pair** as a
two-element Array (or nil); Crystal's Hash has none of these methods. An arm
that routes the helper to
`(h).to_a.min_by(?) { |k, v| … }.try { |kv| [kv[0], kv[1]] }` should reproduce
it — the same pair-materialization that iteration 373 used for `sort_by`.

## Measurement

The arm fired for three programs (all previously REFUSED) and made **all three
worse** — `REFUSED → BUILDFAIL`:

- `test_hash_min_max_find`: `pair = max_v({…}); pair[0]` —
  `undefined method '[]' for Nil (compile-time type is (Array(…) | Nil))`. The
  helper's `.try` answer is nilable; inside the METHOD the argument is the
  parameter `h` (the non-empty literal is at the CALL SITE), so the method's
  return stays nilable and the caller's index read cannot compile.
- `test_hash_nil_block_body`: `undefined method '<=>' for Nil` (the nilable key
  reaches a comparison).
- `test_hash_solo_block_pair`: same family.

A refinement that appends `.not_nil!` when the helper's argument is a NON-EMPTY
hash literal is sound but useless here: the literal is at the caller, not
inside the method. Making the method's answer non-nilable needs the call-site
scan (a method whose every call site passes a non-empty literal) — the same
shape as `cr_scan_gap_arrays`, not a tail fix.

## Result

Reverted; the three programs stay REFUSED (their honest state). No source
change, no manifest delta, no status change. Full gate: GATE: green.

## Conclusion

`Hash#min_by/#max_by/#find` need a whole-program "every call site passes a
non-empty hash" fact before the pair materialization is useful; recorded here so
the next attempt starts from the measured failure rather than the arm.

Counts hold: PASS 1,260, DIFF 66, BUILDFAIL 292, REFUSED 6,319.
