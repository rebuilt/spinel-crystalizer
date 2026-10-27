# 2026-10-27 — the nilable-local pin for a bare `nil` write (fixed)

Follow-up to `2026-10-27-nilable-local-nil-write.md`. The previous probe failed
because the registration's GUARD, not the type test, excluded the shape:
`cr_value_maybe_nil` answers only for a fixed set of CALLS (`match`, `gets`,
`fetch`, `index`, ...), so a `NilNode` write never reached the type test at all.

## Change

- The registration now also fires for `nt_kind(val) == NK_NilNode`: a local bound
  to a bare `nil` is nilable by construction, so a nil-intolerant receiver read
  asserts `.not_nil!` (Ruby's failure on a nil receiver).
- `=~` / `!~` were added to the nil-tolerant receiver set (`nil?`, `inspect`,
  `to_s`): `NilClass` defines both, so `n =~ /x/` must not assert. Without this
  the change turned `test_nil_match_op_variable` PASS → DIFF (NilAssertionError
  instead of nil).

## Result

- `test_bundle_classd_50`: BUILDFAIL → PASS.
- `test_inlined_ensure_tail_resource_idiom`: BUILDFAIL → PASS (bonus).
- `test_nil_match_op_variable` stays PASS (the `=~` exclusion).
- Manifest 6 programs, all re-run: 3 PASS, no status regressions. Gate green.
