# 2026-11-17 — literal-receiver measurement, then the ivar-append family

## Item A: is any program refused on a literal-receiver mutator?

Hypothesis (from the handoff): a bare `NK_StringNode` receiver for `<<` /
`concat` / `strip!` / `upcase!` is a fresh mutable String under the corpus
oracle, so claiming it should buy PASSes.

Measurement. A Prism walk over all 9,199 `test/*.rb` programs listed every
`CallNode` whose receiver is a `StringNode` and whose name is in the mutator
set (14 sites in 9 programs):

```
ruby /tmp/scan_prism.rb   # prints file:line name
```

then each program was emitted + built + run against CRuby:

| program | status at HEAD |
| --- | --- |
| issue_3314_clear_direct_receiver | PASS |
| string_conformance_batch6 | PASS |
| string_frozen_mutation_raises | PASS |
| string_slice_bang_two_arg_nonvar_recv | PASS |
| string_literal_mutator_frozen | REFUSED — also needs `[]=`/`prepend` |
| string_mutator_receiver_once | REFUSED — needs `append_as_bytes`/`bytesplice` |
| string_slice_bang_regexp_arm | REFUSED — on the `slice!` arity shape |
| string_slice_bang_two_arg_range_arg0_type_error | REFUSED — same |

**Zero programs are refused solely on a literal-receiver mutator**, so the arm
would be corpus-dead. The literal-ARGUMENT slice (`cr_scan_is_spstr` answering
for a bare StringNode handed to a `String | SpStr` parameter) was measured too:
a `cr_scan_is_spstr_arg` wrapper at the two call-site marking loops changed the
emission manifest by **zero** programs. Both reverted; no source change.

## Item B: the ivar-append family (landed)

`test/ivar_append_accumulator` refused on exactly one line,
`@out << i.to_s << ","`, and `test/hash_value_into_appended_ivar` on
`@label << "!"`. Four measured pieces:

1. **chain receiver.** The outer `<<`'s receiver is the inner append's answer,
   which the emitter spells `sp_mut_shovel`/`sp_mut_concat` and Crystal types
   `SpStr?`. `cr_str_append_chain_recv` walks the chain (depth-bounded, both
   `<<` and `concat`, one argument, no block) and the arm emits
   `sp_mut_shovel(sp_nil_recv(<inner>, "<<"), <arg>)` — Ruby's NoMethodError
   for the nil arm.
2. **a transform's answer is a fresh mutable String.** `@tail = v.upcase;
   @tail << "!"` silently dropped the appends (the ivar slot is
   `String | SpStr`, the value was a plain String). `cr_str_transform_value`
   recognises a String transform call and an ivar store into a
   `cr_ivar_is_spstr` slot now wraps it: `@tail = SpStr.wrap(v.upcase())`.
   The value is fresh, so nothing aliases it.
3. **reader union.** `d.out.sub("0", "X")` on `String | SpStr` did not
   compile. The `sp_strx_any` gate now also accepts a receiver whose emitted
   type may be an SpStr (`cr_read_may_spstr` / `cr_call_returns_spstr_ivar` /
   `cr_ivar_read_is_spstr`) and the helper gained two `SpStr` arms that
   delegate to the String arm on `.to_s`.
4. **hash-value block parameter.** `cr_scan_hash_value_param` answers the
   VALUE parameter of a block over a hash LITERAL whose values are the handle
   (`{ "label" => +"Ada" }.each do |k, v| … end`), so the callee's parameter is
   `String | SpStr` and the ivar it is stored into is too.

Manifest delta: 18 programs. The 18-program corpus run is **18 PASS**; the two
targets move REFUSED→PASS (byte-identical to CRuby) and the other sixteen keep
their PASS. No new DIFF, no PASS regression.

## Counts

Before: PASS 2,053 / DIFF 32 / BUILDFAIL 107 / REFUSED 6,965, manifest 2,194.
After: **PASS 2,055 / DIFF 32 / BUILDFAIL 107 / REFUSED 6,963**, manifest
2,196 emitted. Gate green (agree=118 refuse=17 diverge=0).
