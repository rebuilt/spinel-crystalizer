# 2026-11-20 (phase n19): the split helpers read the mutable String's buffer

## Frontier re-survey (the handoff asked for it: n16's counts predate n17/n18)

`scripts/crystal_obstacle_survey.sh` at HEAD (before the change): 9,159 programs,
6,858 refused, 2,372 carrying exactly ONE deduped obstacle. First-obstacle
histogram, top rows: `method 'X' is not in the Crystal subset` 990, poly/unknown
ivar 820, keyword/rest parameters 552, yielding method beside a poly receiver
325, class-body statement 288, class named like a Crystal generic 196,
exception-catch mapping 152 + 118, lambda/proc 140, `Crystal's Object has no such
method` 131, 64-bit overflow 113, pattern matching 100, positional keyword hash
100, immutable-String `<<` 98, `super` chain 94. Sole-obstacle name histogram (359
name/test pairs) is in `/tmp/exp/n19/sole_names.tsv`.

`scripts/crystal_buildfail_survey.sh` over a fresh emit+build of all 104 HEAD
BUILDFAIL programs (`/tmp/exp/n19/bfhead/`, logs in `logs/`) is a flat tail: the
largest first-error cluster is 3 (`undefined method 'X' for SpValue`), and 248 of
the errors are singletons. The row this rung works: five programs fail with
`expected argument #N to 'X' to be String, not SpStr` — a helper that wants an
immutable `String` handed the shared mutable buffer. Two of those five are the
`split` helpers:

    test_invalid_utf8_split_one_and_setbyte   test_rescue_modifier_empty_container

## The discriminating measurement

`test/invalid_utf8_split_one_and_setbyte.rb` binds `s = String.new("a\xff,b")`
and `t = "é".dup`, both of which the n12/n16 rungs bind as the shared-mutable
`SpStr`, and then only READS them through `split`. HEAD emits

    p(sp_regex_split(s, /,/, 1_i64))
    p(sp_ruby_split(s, ",", 1_i64))
    ...
      p(sp_regex_split(t, /,/))

and `crystal build --release` dies at the first:

    In tgt_head.cr:1763:18
      1763 | p(sp_regex_split(s, /,/, 1_i64))
                              ^
    Error: expected argument #1 to 'sp_regex_split' to be String, not SpStr

The analyzer types a mutable String `TY_STRING`, so the call takes the
`TY_STRING`-gated helper arm; only the emitter knows the receiver is `SpStr`
(`g->spstr_locals` / `cr_value_is_spstr`). That mismatch is the whole seam.

The union path already answers this way: the `cr_split_recv_unionish` arm emits a
`case` whose `when SpStr` branch takes `__spN.to_s`. `split` is the cheapest place
to take the same answer for the definite receiver because it is READ-ONLY — Ruby's
answer is a fresh Array of fresh Strings, so no identity or later-mutation
question arises (unlike the parked VALUE-model sites, where the handle has to stay
live). Hand-patching `tgt.cr` to `sp_regex_split((s).to_s, ...)` /
`sp_ruby_split((s).to_s, ...)` / `sp_regex_split((t).to_s, ...)` built and printed
byte-identical output to live CRuby 4.0.9 (and to the pinned
`test/invalid_utf8_split_one_and_setbyte.rb.expected`), which is the proof before
writing the emitter arm.

## The change

`cr_emit_str_subject(g, recv)` — emit `(<recv>).to_s` when `cr_value_is_spstr`
proves the receiver is the mutable buffer, the expression unchanged otherwise —
used at the two `TY_STRING`-gated arms, `sp_ruby_split` (String separator) and
`sp_regex_split` (Regexp separator). No runtime change: both helpers are gated
(`uses_ruby_split` / `uses_regex_split`) and already take `s : String`.

## Result

Manifest delta exactly ONE row of 9,159 (2,308 emitted, unchanged — the program
was already emitted and merely failed to build):
`test_invalid_utf8_split_one_and_setbyte` BUILDFAIL -> **PASS**, byte-identical.

The whole `split` population — 222 programs whose source mentions `split` —
re-run through `scripts/crystal_corpus.sh` (`/tmp/exp/n19/splitrun`, 4 jobs):
PASS 63, BUILDFAIL 3, REFUSED 156, no DIFF/EXITDIFF. Against
`test/crystal_corpus_baseline.txt` that is exactly ONE transition (the target,
62 -> 63 PASS) with 0 PASS regressions and 0 new DIFF. Gate green: build,
refusal gate, manifest, inventory clean at 34 rows,
`crystal-difference-test: PASS (agree=129 refuse=16 diverge=0)`.

## Measured and NOT landed

* `test/strarray_push_handle_gc` (n18's item (1)) is three seams, not one:
  (a) `sp_shovel_any(x, "!")` with `x : Int64 | SpStr` — the union restriction
  rejects the Int64 member even though Ruby only ever runs the String path;
  (b) the mixed literal that element comes from must become the boxed carrier,
  which is the parked container-widening model (1 PASS for 10 exposures at
  iteration 707); (c) the element's later reads. An `is_a?` `case` for (a) alone
  does not build the program, so the item stays parked.
* `intersect?` and the Array set operations cannot be landed by renaming to
  Crystal's `&`/`-`/`|`: Ruby's set operations compare with `hash`/`eql?`,
  Crystal's with `==`. Probed — for an element whose class defines `==` but not
  `eql?`, `b & f` answers `[2, 3]` where CRuby answers `[]`. Landing the rename
  alone would turn `test_poly_array_set_eql` PASS->DIFF; the family needs
  eql?-based set operations.
* Rational/Complex: Crystal has no `Rational` *constant* (`struct Rational`
  exists, `Rational(1, 2)` is a macro), and the `SpRational` value from phase n8
  has no arithmetic; the numeric-model rung that would need it is larger than
  this loop's item.
* `String#scrub!`, `String#+` on a mutable receiver, and
  `test_rescue_modifier_empty_container` are each multi-seam (their second error
  is a program setter/constructor/hash slot that wants the parked mutable-String
  VALUE model), so they stay BUILDFAIL.
* Residual in this family: the `split` union arm's `Nil` member. A receiver that
  may be nil lands in the union `case`'s `else`, which raises Ruby's
  `no implicit conversion of NilClass into String` where Ruby raises
  `NoMethodError: undefined method 'split' for nil`. No corpus program reaches it
  (no DIFF moved), so it is recorded debt, and it is this note's first NEXT item.
