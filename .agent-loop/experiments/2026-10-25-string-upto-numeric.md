# 2026-10-25 — `String#upto` block value and numeric all-digit ranges

- Date: 2026-10-25 (iteration 17)
- Corpus key / file: `test_string_upto_and_range` (DIFF, fixable)
- Hypothesis: two independent divergences — the block form of `String#upto`
  answered nil instead of the receiver, and all-digit endpoints were walked
  lexicographically instead of numerically.
- Cheapest discriminating test: emit/build/diff the target; inspect the
  desugared form (the analyzer rewrites `"a".upto("c") { }` to
  `("a".."c").each { }` and records the original receiver in
  `enum_self_result`).

## Evidence

```
Ruby: "a".upto("c") { }        -> "a"
      "9".upto("11").to_a      -> ["9", "10", "11"]
      ("9".."11").to_a         -> ["9", "10", "11"]
Crystal backend: nil, [] and []
```

`desugar_string_upto` (analyzer) already sets `enum_self_result`; the C backend
honours it, the Crystal emitter did not. Crystal's String Range compares
lexicographically, so a digit range is empty.

## Change

1. **`enum_self_result`** at the top of `cr_emit_call`: evaluate the rewritten
   walk, then answer the original receiver —
   `(<call>\n<receiver>)` — gated to a side-effect-free receiver
   (`cr_node_is_pure_read`: literals, local/constant/ivar reads, self), since
   the receiver is also the walk's first endpoint and would otherwise be
   evaluated twice. A recursion guard keeps the wrapper from re-wrapping.
2. **Numeric digit ranges**: when both endpoints are String literals of ASCII
   digits, `to_a` and `each` (block or blockless — the latter is the desugared
   `String#upto`) emit `sp_str_upto_digits(lo, hi, excl)`, a helper appended
   only when used. It walks by Ruby's digit `succ` (`"09" -> "10"`, `"99" ->
   "100"`) with the numeric limit, and handles inclusive/exclusive and
   reversed endpoints. Ruby's observed behaviour:

   ```
   "09".upto("11").to_a -> ["09", "10", "11"]
   "9".upto("011").to_a -> ["9", "10", "11"]
   "9"..."11"           -> ["9", "10"]
   "10".upto("9")       -> []
   ```

   all reproduced by the helper's standalone probe.

## Result

- Target: DIFF → **PASS** (all 15 lines).
- Manifest changed for exactly four programs, all string-upto/range tests:
  `test_string_upto` and `test_string_range_to_a` (baselined PASS) were
  re-run and **stay PASS**; `test_string_range_walk_upto` stays BUILDFAIL;
  the target is the gain.
- 4-file subset: 3 PASS, 1 BUILDFAIL (unchanged).

## Conclusion: keep

The `enum_self_result` wrapper is the C backend's semantics applied to the
Crystal emitter (gated to safe receivers), and the numeric range helper is
exactly Ruby's digit walk, evidenced against CRuby's leading-zero and
exclusive cases.

## Follow-up

Non-literal digit ranges (`r = "9"..limit`) still walk lexicographically; the
emitter could route all String ranges through a runtime dispatcher, but the
literal case is what the corpus exercises and keeps the blast radius measured.
