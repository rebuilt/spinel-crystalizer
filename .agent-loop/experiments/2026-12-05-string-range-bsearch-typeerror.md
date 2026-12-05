# `Range#bsearch` on a String range raises Ruby's TypeError (phase n280)

## Hypothesis

`test/string_range_overlap_bsearch` emits a plain Crystal `.bsearch` on
`("a".."e")`, `("a"..)`, `(.."e")` and on `boxed[0]` (a mixed-literal element
typed `Int64 | Range(String, String)`). Crystal instantiates its numeric bsearch
and refuses `undefined method '-' for String`. CRuby only searches a NUMERIC
range, so each of these answers `TypeError` naming the begin's class before the
block runs; the emitter should raise exactly that.

## Measurement

CRuby 4.0.9 (the oracle):

```
$ ruby -e 'def err; yield; rescue => e; [e.class,e.message]; end
  sr=("a".."e"); se=("a"..); sb=(.."e"); sx=("a"..."e")
  p err { sr.bsearch { |x| x >= "c" } }
  p err { se.bsearch { |x| x >= "c" } }
  p err { sb.bsearch { |x| x >= "c" } }
  p err { 1.bsearch { |x| x >= 3 } }
  boxed=[sr,1]; p err { boxed[0].bsearch { |x| x >= "c" } }'
[TypeError, "can't do binary search for String"]
[TypeError, "can't do binary search for String"]
[TypeError, "can't do binary search for NilClass"]
[NoMethodError, "undefined method 'bsearch' for an instance of Integer"]
[TypeError, "can't do binary search for String"]
```

A hand-patch of the four emitted call sites (the STR_RANGE receiver bound once
and raising; the mixed-literal receiver as a `case` with `when Range` raising
and the else arm raising `NoMethodError` naming the value) built and produced
stdout byte-identical to CRuby.

## Implementation

Two arms in `cr_emit_call_special`, right after the Float `bsearch` arm:

1. `srt == TY_STR_RANGE`, block, no args: `(__spbsrN = <recv>; raise(TypeError.new(
   "can't do binary search for " + (__spbsrN.begin.is_a?(String) ? "String" :
   "NilClass"))))`. The analyzer types both `("a"..)` and `(.."e")` as
   TY_STR_RANGE with a NULL endpoint (`analyze_infer.c:11009-11014`), so the
   begin's `is_a?(String)` test answers String vs NilClass.
2. `cr_mixed_literal_str_range(g, recv)` (a new helper beside
   `cr_mixed_literal_elem`): the read's literal holds a TY_STR_RANGE element and
   every other element is a kind Ruby answers `bsearch` with NoMethodError
   (`cr_bsearch_nomethod_kind`: Int/BigInt/Float/String/Strbuf/Symbol/Bool/Nil/
   Time/Regexp/Rational/Proc/Exception/MatchData). A numeric Range, an Array or
   any other Enumerable member is deliberately absent, so such a literal keeps
   the old path. The arm emits one `case`: `when Range` raises by the begin's
   class, `else` raises `NoMethodError.new("undefined method 'bsearch' for " +
   sp_nmethod_recv_name(x))`.

Both arms set `rb_exc_type`; the mixed arm also sets `rb_exc_no_method` and
`uses_nmethod_recv_name`. A program class named TypeError keeps the old path.

## Result

- The target is **BUILDFAIL -> PASS**, byte-identical to CRuby.
- The emission manifest delta is exactly that one program (all 9,159 checked).
- The 33-program `bsearch` subset (every `test/*.rb` naming it, plus
  `test_range_local_passed_to_call`) reports exactly one transition: the target.
  The 8 PASSes (Int-range `sp_bsearch_range`, Float-range `sp_bsearch_float`,
  `test_range_local_passed_to_call`, ...) hold, 0 PASS regressions, 0 new DIFF.

## Not claimed

A definite numeric `Range` keeps `sp_bsearch_range`/`sp_bsearch_float`; an
`Array#bsearch` (Ruby's Enumerable) is untouched; a String range reached through
a poly receiver without a mixed literal stays on its old path.

## Bookkeeping (finished 2026-12-05, same phase)

The interrupted working tree carried a manifest generated mid-edit: beside the
target it also rewrote `test_mutable_string_container_shapes` and
`test_range_overlap_array_flatten_depth` (neither mentions `bsearch`). A fresh
`crystal_emission_manifest.sh generate` from the committed sources differs from
`HEAD` in exactly ONE row, the target. The stale rows were discarded; the
committed manifest is that one-row delta. No DIFF inventory row is owed (the
phase moves BUILDFAIL->PASS and adds no DIFF).
