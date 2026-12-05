# The boxed-value `=~` seam and the `Char` box arm (test_issue_3187)

Item: the sibling of the n276 `sp_box` rung (STATE `## NEXT`, iteration 29).

`test/issue_3187.rb` tokenizes four expressions:

```ruby
expr.scan(/\s*(\d+\.\d+|\d+|[+\-*\/()]|[a-z]+)/) { |m| tokens << m[0] }
...
kinds = toks.map { |t| if t =~ /\A\d/ then "NUM" ... }
```

## Measured seams at HEAD

1. The scan pattern has ONE capture group, so Ruby hands the block the captured
   String and `m[0]` is a one-character String. The runtime helper
   (`sp_scan_ruby`) types its block parameter `String | Array(String?)`
   (it decides per match at run time), so the emitted `m[0_i64]` is Crystal's
   `Char | String | Nil` and the boxed store had no `sp_box` overload:
   `expected argument #1 to 'sp_box' to be (...), not (Char | String | Nil)`.
   Hand-patched `def sp_box(v : Char) : SpValue; SpValue.new(v.to_s); end`
   builds, and `v.to_s` is exactly Ruby's one-character String (probed).
2. After that, `t =~ /\A\d/` is a `SpValue` receiver: Crystal's `Object#=~`
   answers nil for every receiver, so every token rendered "OP" where CRuby
   answers NUM/ID/OP (measured diff: all-OP output).

## Landed

- `uses_box_char` + a gated `sp_box(v : Char)` arm. The flag is set by
  `cr_may_char_box` in `cr_emit_boxed`: the boxed value is an index read
  (`[]`/`at`) of a `String#scan` block's required parameter, where the scan's
  pattern is a Regexp literal with a capture group (the parent map is set before
  emission, so the enclosing block and its call are walked directly).
- `uses_box_match_index` + a gated `sp_box_match_index(v : SpValue, re : Regex)`
  helper: the Raw is unboxed (a nested SpValue recurses, SpStr uses `.to_s`, a
  String uses Crystal's `=~`, anything else answers nil exactly as Ruby's
  `Object#=~`). The call arm claims `=~` with a Regexp literal operand and a
  receiver `cr_recv_boxed` proves is boxed, or a block parameter of an iterator
  over a `TY_POLY_ARRAY` carrier (`cr_read_is_boxed_elem_param`; the unchecked
  `widen_block` binding makes that parameter the SpValue itself). A
  `uses_last_match` program records the match through a gated
  `SpLM.eq(v : SpValue, re : Regex)` overload (same unboxing) so `$~`/`$1`
  follow Ruby.

The `TY_POLY_ARRAY` receiver is NOT registered into `poly_elems` generally: that
widening was measured FIRST and reverted (72 changed programs, because every
call on such a parameter would move to the dispatch seam). The narrow
`cr_read_is_boxed_elem_param` keeps the change to this arm.

## Measurement

- `scripts/crystal_emission_manifest.sh check`: exactly ONE changed program,
  `test_issue_3187`.
- the target builds and its stdout is byte-identical to CRuby (all 4 lines).
- a 247-program subset (every `test/*.rb` mentioning `=~` or `.scan`) run
  through `scripts/crystal_corpus.sh`: 106 PASS / 137 REFUSED, exactly ONE
  transition against the baseline — `test_issue_3187` BUILDFAIL→PASS — with 0
  PASS regressions and 0 new DIFF. Every other program's emission is unchanged,
  so no other verdict can move.
- canary `test_regexp_hash_flags` (n276's gain) re-ran PASS.

## Result

`test_issue_3187` BUILDFAIL -> PASS, byte-identical to CRuby. The `SpValue#=~`
surface is now Ruby's for a boxed String; a boxed non-String answers nil, which
is Ruby's `Object#=~`.
