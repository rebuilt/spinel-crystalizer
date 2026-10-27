# 2026-10-28 — `sub`/`split` on a union receiver, retried with the union fact

- Date: 2026-10-28 (driver iteration 40 / loop 81)
- Context: iteration 69 parked this cluster because the analyzer type was String
  while the emitted type was a union from a mixed-literal read. Since iteration
  73 there is `cr_value_emitted_union`, so the retry keyed on it.
- Outcome: the branch now FIRES (`t=50`, `union=1` confirmed by a debug dump),
  and the helpers compile — but the exposed semantics are a different rung.

## Measured

- `test_boxed_split_regexp_limit`: BUILDFAIL → build → DIFF. Crystal's
  `String#split(regex, limit)` does not keep capture groups the way Ruby does:
  `"a1b22c333d".split(/(\d)/, 3)` is `["a", "b", "c", "d"]` in Ruby but
  `["a1b22c333d"]` through the helper. The concrete String arm only routes
  String/nil separators through `sp_ruby_split`; a Regex separator keeps
  Crystal's split, so a Ruby-exact split needs the capture-aware runtime helper.
- `test_cmp_two_elem_reads` and `test_poly_recv_string_shortcut_beside_class_method`:
  the `sub` call now compiles, and both die later on
  `expected argument #1 to 'String#<=' to be String, not Int32` — a comparison
  operator on a union/nilable receiver (the same missing dispatch as the binop
  family, for `<=`).

No PASS, one new DIFF would be needed, so the source was reverted. The cluster
stays parked; the unblocks are now narrower: (1) a capture-aware
`sp_ruby_split_regex(s, re, limit)` and (2) the union-friendly `<=`/`>=`
comparison dispatch.
