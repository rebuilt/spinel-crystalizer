# 2026-11-24 (n81): `Range#overlap?(other)` — the rule is the later BEGIN, and two beginless ranges still compare their ends

## Item

Four corpus programs are refused today with `spinel: Range#overlap? is not
translatable (Crystal 1.21 has no Range overlap predicate)`:
`test_range_overlap_empty_boxed`, `test_int_float_exact_compare`,
`test_range_overlap_array_flatten_depth`, `test_string_range_overlap_bsearch`
(`SPINEL_CRYSTAL_WHYS=1` names `overlap?` as each one's ONLY obstacle).
Iteration n80 had measured a version of this and lost it before commit, so the
rule had to be re-derived, not copied.

## The design question, answered by programs

n80's note took the rule from range.c's `range_overlapping_p`: "both endpoint
tests ANDed, with the `first == last` case gated on either side excluding its
endpoint". Two probes disproved that shape.

`/tmp/opencode/n49/formula5.rb` — all constructible ranges over
`{0,1,2,5,1.0,2.5,"a","e",nil}` (begin × end × exclusivity), CRuby as the
oracle — 200 mismatches out of 3,136 for the endpoint-AND model, e.g.
`(1..5).overlap?(4..9)`: both endpoints lie in the other range, so the AND
answers TRUE where CRuby answers TRUE too, but `(0..5).overlap?(-3..10)` — no
endpoint inside the other, CRuby TRUE — and `(0..5).overlap?(2..8)` where the
same shape answers TRUE, together show the endpoint tests are neither necessary
nor sufficient. What CRuby actually does is take the **later begin** and ask
whether each range reaches it.

`/tmp/opencode/n49/formula6.rb` — that rule, with an incomparable compare
treated as "reaches" — 0 mismatches on the same 3,136 pairs. But it kept a
shortcut: "a nil begin is -∞, so it is inside every range".
`/tmp/opencode/n49/formula7.rb` widened the grid (nil begin × nil end ×
exclusivity, and a String/Integer mix) and the shortcut died: `(..1).overlap?(.."a")`
is FALSE in CRuby, `(0..5).overlap?(.."a")` is FALSE, `("a".."z").overlap?(..1)`
is FALSE. So a nil begin is -∞ for the *begin* max but the ENDS are still
compared when both ranges are beginless, and an incomparable compare answers
`false` — it never raises.

`/tmp/opencode/n49/formula8.rb` is the rule that survived, mirroring the
emitted helper line for line:

* both ranges non-empty (`begin > end`, or `begin == end` and the end exclusive;
  a nil bound or an incomparable compare is not "beyond");
* if **both** begins are nil: answer `false` iff the two ends are both present
  and incomparable, otherwise `true`;
* otherwise `lo = max(begin1, begin2)`, an incomparable compare answering
  `false` (a nil begin loses to any value, un-compared), and the answer is
  `reaches?(lo, end1, excl1) && reaches?(lo, end2, excl2)` where
  `reaches?` is `true` for a nil end, `false` for an incomparable compare,
  `!excl` when the point equals the end, else `point < end`.

Result: **0 mismatches** over 26,244 + 26,244 = 52,488 constructed pairs
(a pair whose own construction raises `bad value for range` is skipped — Ruby
4.0 refuses `Range.new(0, "a")`, so an in-range incomparable pair cannot exist).
Errors, probed with `/tmp/opencode/n49/probe_err.rb`:

* a non-Range argument: `TypeError: wrong argument type Integer (expected Range)`
  (nil renders `NilClass`);
* a non-Range receiver: `NoMethodError: undefined method 'overlap?' for an
  instance of Symbol`, and `for nil` for nil;
* the compare itself never raises — `(1..5).overlap?("m"..)` answers `false`.

## Implementation

Runtime, not compile-time: the operands are values and the answer needs
CRuby's ` <=> ` across kinds, so it goes in the gated prelude as
`sp_range_overlap(r, o)` plus `sp_ov_empty` / `sp_ov_reaches` / `sp_ov_from`,
reusing `sp_cmp_may` from the `uses_cover_any` block (the same shape as
`sp_covers_any` / `sp_includes_any`). The call arm claims `overlap?` with one
argument on `TY_RANGE` / `TY_STR_RANGE` / `TY_FLOAT_RANGE` / `TY_POLY` /
`TY_UNKNOWN` receivers and is gated `!cr_any_method_named(g, name)` so a program
that defines `overlap?` keeps its own dispatch. `class TypeError < Exception` is
emitted with the block when the program does not declare it.

One live bug found by measurement, not reading: the first `sp_ov_reaches` ended
`c < 0 || !excl`, which reached a point ABOVE an inclusive end.
`test_range_overlap_empty_boxed` printed 2 wrong lines out of 19 —
`(1..5).overlap?(6..7)` and `(1..).overlap?(..0)` — until the equality arm
became `return !excl if c == 0` on its own line.

## Measurement

* ledger: `scripts/crystal_difference_test.sh` gained `expect_agree
  range_overlap` (12 shapes: inclusive/exclusive meeting, beginless/endless,
  the empty range, a Float and a String range); `agree=132 refuse=17 diverge=0`;
  the stale `expect_refuse "Range#overlap?"` pin was removed from
  `scripts/crystal_reject_test.sh`.
* manifest delta: exactly the 4 overlap programs, nothing else.
* 27-program targeted subset (22 canaries + the 4 targets):
  `PASS 21 / DIFF 2 / BUILDFAIL 3 / REFUSED 1`. The DIFFs are
  `test_int_float_exact_compare` (this rung, see below) and
  `test_srange_step_inspect` (n78's owed row — its emitted `.cr` is NOT in the
  manifest delta, so the divergence is pre-existing, not this change). The
  BUILDFAILs are the two targets below plus the baselined
  `test_embedded_nul_promoted_handle`. `test_proc_call_wide_args` still refuses.
* per-program: `test_range_overlap_empty_boxed` **REFUSED→PASS**, byte-identical
  to CRuby. `test_range_overlap_array_flatten_depth` REFUSED→BUILDFAIL on
  `Array#flatten(1)` (Crystal's `Array#flatten` takes no depth argument).
  `test_string_range_overlap_bsearch` REFUSED→BUILDFAIL inside
  `range/bsearch.cr` (`from + ((to - from) >> 1)` does not compile for a String
  range). `test_int_float_exact_compare` REFUSED→**DIFF**: it builds and the
  divergence is the parked exact Integer-vs-Float compare family
  (`9007199254740993 == 9007199254740992.0` — CRuby `false`, Crystal converts the
  Int64 to a double), from its very first line. `overlap?` is not what it
  diverges on; its inventory row (`float-math`, structural) is OWED at the next
  adoption, because the inventory script fails on a row whose program is not
  yet DIFF in the newest run.

## Conclusion

Land it: +1 PASS, 2 REFUSED→BUILDFAIL at their own next (parked) seams, 1
REFUSED→DIFF on a parked family with its row named. `overlap?` is no longer a
refusal, and the ledger pins the rule that 52k probe pairs established.
