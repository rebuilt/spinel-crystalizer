# 2026-12-06 — `frozen?` on statically frozen receivers (File:: constants, ENV copies)

Item: STATE `## NEXT` — "`frozen?` on the receivers that are STATICALLY frozen".
Phase n307 of the 2026-12-06 run. HEAD at start: `5637e3401`
(claim 2,716 PASS / DIFF 38 / EXITDIFF 2 / BUILDFAIL 118 / REFUSED 6,285;
measured run `20261206-085205` = 2,708).

## Why this bucket

`frozen?` is the sixth-largest sole-obstacle bucket (19 programs, 11 of them
claimable by the iteration-480 census). Iteration 480 landed the immediate kinds
and the "no `freeze` in the program" static `false` arm; iteration 916 added the
`SpFrz` identity registry for objects; n20 added the exception arms. What is left
in the bucket is a receiver whose value the emitter can prove frozen but has no
static answer for: `File::SEPARATOR`/`PATH_SEPARATOR`/`NULL`, and the Strings the
`ENV` accessors hand out.

## Probes (CRuby 4.0.9, and `SPINEL_CRYSTAL_WHYS=1` + hand-patched `.cr`)

    test: ruby -e 'p File::SEPARATOR.frozen?, File::PATH_SEPARATOR.frozen?, File::NULL.frozen?'
    => true, true, true

    test: p ENV["HOME"].frozen?, ENV.fetch("HOME").frozen?, ENV["NOPE"].frozen?,
            ENV.delete("X").frozen?   # with and without a frozen_string_literal header
    => true, true, nil, nil        (independent of the magic comment)

So Ruby copies the value out of the environment and freezes the copy. The same is
true of `ENV.to_h[k]`, `ENV.to_a[0][0/1]`, and `ENV.each { |k, v| }`.
`ENV.assoc(k)` / `ENV.rassoc(v)` are the exception — they keep the *supplied*
object, which is why `ENV.assoc(k)[0].frozen?` is `false` for a literal key under
no magic comment and `true` under one:

    test: k = "HOME"; p ENV.assoc(k).frozen?, ENV.assoc(k)[0].frozen?, ENV.assoc(k)[1].frozen?
    => true, false, true
    test: p ENV.rassoc(v)[0].frozen?, ENV.rassoc(v)[1].frozen?   # v = ENV["HOME"]
    => false, true

`ENV.key(v)` answers a fresh mutable copy on a hit and nil on a miss, so its
`frozen?` is not statically decidable and is left refused.

    test (hand-patched emitted .cr for env_pair_frozen_reads, file_string_consts_frozen):
    crystal build --release && ./x.out vs ruby prog.rb  => byte-identical

## Scoping measurement (which programs this actually moves)

`grep -l frozen\? test/env_*.rb`, `test/*file_string*` and the 38-row DIFF
ledger's `frozen?` members, then `SPINEL_CRYSTAL_WHYS=1 bin/spinel … -S` on each:

| program | sole obstacle? | moves? |
|---|---|---|
| `test_file_string_consts_frozen` | yes | REFUSED→PASS |
| `test_env_pair_frozen_reads` | yes | REFUSED→PASS |
| `test_env_frozen_reads` | yes, but `ENV.fetch(k, <unfrozen default>)` + block-param taint + `find`/`compact` propagation | stays REFUSED |
| `test_env_frozen_mutators` | no (`Hash#[]` on `TY_ENV`) | no |
| `test_env_op_assign` | no (`ENV[k] \|\|=`) | no |
| `test_env_mutation_surface` | no (`setenv` identity through a Struct) | no |
| `test_env_delete_block_values`, `test_env_snapshot_argument_order`, `test_nil_string_receiver_raises`, `test_env_fetch_default_no_coercion`, `test_hash_env_*` | no (poly `frozen?`, poly `delete`, poly `include?`, `Integer#-@`, …) | no |

Which arm serves which program, read off the EMITTED code (not off the shape the
program is written in — this correction matters, an earlier draft of this note had
it backwards):

- `test_env_pair_frozen_reads` needs ONLY the ENV-copy arms. Its `frozen?` reads
  fold to BARE constants — `p(false, true)`, `p(false, false)`, `p(false)` —
  because `ENV.assoc(k)`/`ENV.rassoc(v)` emit through `sp_env_assoc`/`sp_env_rassoc`
  and every element read answers a constant (the pair is a frozen copy; `[0]` is
  the ARGUMENT, so it recurses to the literal's `fzl` flag / the ENV copy).
  The analyzer lowers `ENV.to_h`, `ENV.assoc` and `ENV.rassoc` all to the same
  receiverless `__env_to_h` call, which is why `cr_recv_is_env_hash` has to read
  the call NAME and not a receiver node.
- `test_file_string_consts_frozen` needs the File:: constant arm AND the runtime
  kind test: `w = ARGV.empty? ? File::SEPARATOR : +"x"` pins `w` as
  `String | SpStr`, and the emitted answer is `unless (w.is_a?(String))` /
  `p(w, (w.is_a?(String)))` — `cr_frozen_kind_test`.

`cr_frozen_kind_test` replaced an earlier *static* branch fold, which measured a
manifest delta of ZERO programs (it required the conditional to be re-evaluable
as a constant, and no corpus program has that shape). The kind test does not
re-evaluate the predicate at all: it asks each arm, and when the answers differ
it tests the arm KIND at run time — the SpStr arm is identified by
`cr_value_is_spstr`, the other by `comp_ntype == TY_STRING`, and a local whose
single write is the conditional is followed with `cr_local_single_write_value`.
It is gated on `!g->has_freeze_call` (a program that freezes things can make a
`String` answer false by other means only through the registry, which Strings
are not in) and on both arms being single expressions.

## Result

Landed: the File:: String-constant arm (`cr_file_const_frozen_str`, guarded so a
program that declares its own `File`, or a lexical `File`, keeps its answer), the
ENV-copy arms (`cr_recv_is_env_hash` + `cr_env_copy_frozen`), the runtime kind
test, and the boxed-receiver fold that reads the same static answer through a
boxed slot — **2 REFUSED→PASS** (`test_file_string_consts_frozen`,
`test_env_pair_frozen_reads`), manifest delta exactly those two NEW-EMIT rows
(2,874 → 2,876 emitted), no `-` row, so no already-emitted program's text moved
and no baselined PASS can regress.

Corpus-dead but kept (iteration-680 precedent, probe-verified): the boxed fold.
Stubbing it (`if (0 && fr >= 0)`) and regenerating the whole manifest gives a
**zero-line diff** — neither target reaches it. Its spelling was proved
byte-identical to CRuby by hand-patching `/tmp/opencode/exp/n21b/p5p.cr`.

Measured and REVERTED, two dead ends worth not repeating:

1. A general "follow a single-write local" hop inside `cr_str_frozen_static`.
   Corpus-dead AND wrong: that function is also the mutability/`clone` scan's
   oracle, and the hop turned the baselined PASS
   `test_share_strings_hash_transform_params` into a REFUSED. (The function
   already had one narrow local hop at its `!g->has_freeze_call` arm; that one
   stays.)
2. Keying the nil-use tally (`NilUseTally`) by READ NODE instead of by name, to
   unblock the parked `Index out of bounds` cluster (iterations 594/596/604/607).
   The tally is VISIT-count based on BOTH sides: `nreads` counts visits (a read
   that sits in a CallNode's REF slot and its arg array is counted twice) and
   `cr_mark_narrowed_reads` bumps `nsafe` per visit. Deduping the read visits
   alone made the example worse — `x reads=7 safe=6` became `reads=10 safe=7` —
   so a node-keyed tally has to re-key the narrowing pass in the same step. Not
   a one-rung fix.

Residual on `test_file_string_consts_frozen`: its `w << "!"` on the ternary-bound
local is the PARKED immutable-String `<<` model; the program passes because Ruby
short-circuits `unless w.frozen?` on the SEPARATOR arm, so the append never runs.
`test_env_frozen_reads` stays a named refusal: `ENV.fetch(k, <unfrozen default>)`,
block-parameter taint for `ENV.each`, and `find`/`compact`/`select`/`slice`/
`values_at` propagation.
