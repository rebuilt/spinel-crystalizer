# 2026-11-25 (iteration 59): `gets` answers Ruby's whole line; two rungs measured and left unlanded

Two of the three items the handoff offered, plus the one this turn landed. All
three were measured with the corpus harness (real CRuby oracle, `crystal build
--release`), the frontier re-surveyed at HEAD (9,159 programs, `SPINEL_CRYSTAL_WHYS=1`
per program: 2,338 of the 6,772 refusals are single-obstacle).

## 1. Landed: `gets` / `ARGF.gets` / `STDIN.gets` take `chomp: false` (0 PASS, latent divergence closed)

Hypothesis: Crystal's `gets` family removes the line terminator by default, Ruby's
never does, and the emitter only knew this on one of its two spellings.

Probe (`/tmp/exp/gets/`, subject `a\nb\n` through `ARGF`):

| spelling | answer |
| --- | --- |
| CRuby `while (l = ARGF.gets); p l; end` | `"a\n"`, `"b\n"` |
| Crystal `while (l = ARGF.gets)` | `"a"`, `"b"` |
| Crystal `while (l = ARGF.gets(chomp: false))` | `"a\n"`, `"b\n"` |

`STDIN.gets(chomp: false)` behaves the same (the emitter maps Ruby's `$stdin` to
`STDIN`, so no `$stdin` spelling is needed); a bare `gets(chomp: false)` compiles
and answers the same as `STDIN.gets(chomp: false)`.

The emitter's arm already spelled `gets(chomp: false)` / `ARGF.gets(chomp: false)`
— but only when `!g->nil_ok`. In a NIL-TOLERANT position (`p ARGF.gets`, a
`rescue` clause, an `if`-predicate operand, any read the nil-use pass marks) it
emitted `ARGF.gets()`: Ruby's whole line became Crystal's chomped one. HEAD's
emission of `test_argf_reads_whole_lines` shows the split, at a site whose value
happens only to be measured by `size`:

```crystal
p(sp_len_any(ARGF.gets().not_nil!, "size"))          # HEAD
p(sp_len_any(ARGF.gets(chomp: false).not_nil!, "size"))   # now
```

Change: drop the `!g->nil_ok` precondition and pass `chomp: false` for every
receiver spelling, keeping `.not_nil!` only where nil is unsafe (the nilable
result is Ruby's, so `if gets`, `gets&.x`, `gets || "eof"` still compile).

Measurement:
- emission manifest delta: **exactly 2 rows** of 2,387 emitted —
  `test_argf_reads_whole_lines`, `test_argf_line_with_nul`; both **PASS**
  (`test_argf_line_with_nul` is a stale `REFUSED` baseline row that already
  PASSes at HEAD — checked by rebuilding HEAD's compiler and re-running it —
  so it is not a gain from this step).
- the whole `gets` population that is not refused in the baseline — 33 programs —
  reports **30 PASS / 3 BUILDFAIL, zero status moves**. Nothing else in the corpus
  emits the arm, so no other verdict can move.
- gate: green (agree=132 refuse=17 diverge=0, manifest ok, inventory 32 rows).

## 2. Measured and reverted: boxed `Hash#key?` for the non-literal operand

The handoff's item ("the arm already answers the boxed case for a LITERAL operand;
drop the literal gate"). Refuted twice over.

First, the bucket: the `key?`/`Hash(SpValue, SpValue)#key?` error appears in **78**
programs' obstacle logs but in **0** as their SOLE obstacle; the ten programs whose
bucket STATE names are refused for other reasons — `test_hash_numeric_wave11` and
`test_hash_opassign_missing_key_nil` each list **seven** obstacles
(`[]`, `dig`, `merge`, `values`, `instance_variable_get`, `is_a?`, …), and
`key?` is not one of them.

Second, the widening itself (drop `cr_node_is_literal(g, argv[0])` from the arm, so
a computed boxed key answers Ruby's false instead of refusing) run over its own
manifest delta, the ten programs:

```
0 PASS    8 DIFF    2 BUILDFAIL     (0 PASS lost — none was passing)
```

All eight DIFFs are the same run-time crash, not a `key?` semantic:

```
Unhandled exception: Index out of bounds (IndexError)
```

— the parked out-of-range dynamic index read. So the rung buys nothing and exposes
eight refusals as wrong answers. Reverted.

## 3. Measured and reverted: `Hash.new(default)` in a boxed slot (+1 PASS : 4 DIFF : 20 BUILDFAIL)

Hypothesis: `h = Hash.new(0)` in a slot the analyzer widened (the `poly_hashes`
pin, `sp_str_hash_to_poly`, already exists for hash LITERALS) could emit the boxed
carrier `Hash(SpValue, SpValue).new(<boxed default>)`, which the `test_hash_new_default_*`
programs already build by hand — 25 programs refuse that construction alone.

Built the arm in the `Hash.new(default)` site (the value's emitted type is concrete
and the receiver's pin is not a concrete hash kind) and ran the 25-program delta:

```
+1 PASS (test_array_conditional_alias_widening)
 4 DIFF   20 BUILDFAIL
```

of the 20 build failures **15** are `Hash(SpValue, SpValue)#[]=` refusing a
non-SpValue KEY — the carrier the arm picked is only half a carrier, because the
program's own `h[k] = v` stores were never consulted. `cr_scan_poly_hash_pins`
registers `poly_hashes` only for a literal assignment or a literal `merge!`
argument; the fixpoint that marks `h = Hash.new(0)` (the store sites deciding the
key/value spelling) is the parked boxed-container model. One PASS against four
wrong answers and twenty exposed refusals: reverted, no source change.

## Frontier after this turn (top single-obstacle buckets, measured at HEAD)

486 `method 'X' is not in the Crystal subset` (of which, named from each program's
own obstacle line: `proc` 51, `method` 39, `Complex` 29, `class` 23, the `ffi_*`
family 35, `b` 17, `lambda` 11, `include` 11, `define_method` 11, `rationalize` 7,
`alias_method` 7, `class_eval` 6, `to_h` 5, `Integer` 5, `clone` 5, `bsearch` 5,
`pow` 4, `eval` 4), exception-catch
mapping 191 (parked), poly/unknown ivar 172, pattern matching 79, lambda/proc 79,
class-body statements 63, 64-bit overflow 63, immutable-`String` `<<` 54,
positional keyword hash 53, Object-has-no-such-method 41, `Hash.new(default)` 25,
`constant 'X' (Crystal has no Enumerator)` 15.
