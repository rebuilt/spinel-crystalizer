# `find`/`detect` through `cr_enum_passthrough` (phase n262)

Date: 2026-12-04

## Question

The handoff item: map `__enum_find__`/`__enum_detect__` to Crystal's `find`
(no `detect` in Crystal) for `ty_is_array`/`ty_is_obj_array`/`TY_RANGE`, keeping
the blockless form and the positional form refused.

## Baseline

`grep -l '\.find\b\|\.detect\b' test/*.rb` gives 139 programs.
`scripts/crystal_corpus.sh` over them at HEAD: **7 PASS / 132 REFUSED**,
0 DIFF, 0 BUILDFAIL.

## Attempt 1 — the gate exactly as worded (block form, argc == 1)

139-program run: **8 PASS / 2 DIFF / 3 BUILDFAIL / 126 REFUSED**.

| program | move | cause (measured) |
|---|---|---|
| `block_return_in_spliced_iterator_slot` | REFUSED→PASS | target |
| `int_nil_boxing_at_poly_boundary` | REFUSED→DIFF | unrelated: `a[5]` on `a = [1, 2]` emits `a[5_i64]` and raises IndexError (the parked nil-read/nil-extension cluster) |
| `case_eq_class_value` | REFUSED→DIFF | `klasses.find { \|k\| k === x }` over a boxed/splat receiver |
| `find_block_poly_array` | REFUSED→BUILDFAIL | `r = su([...]).find { }` then `r.node`: Crystal types `find` `S?` and the read does not assert |
| `hash_int_key_nullable_nil` | REFUSED→BUILDFAIL | `[m].find { \|e\| e < 0 }` over a boxed array: block binds SpValue |
| `poly_dispatch_reader_unbox` | REFUSED→BUILDFAIL | element type is a union (`E | String`), `.name` fails |

The DIFF is not fixable from the find side: the program's `a[5]`/`a[9]`
reads are a pre-existing wrong translation the refusal was hiding (state-592's
measured "nil flow through locals" blocker).

## Attempt 2 — require a nil-tolerant RESULT use

Crystal's `find` is `T?` while the analyzer types the result concretely, so a
use that calls a method on it does not compile. `cr_find_result_nil_safe`
accepts only: a discarded statement, a `p`/`puts`/`print`/`pp` argument, a
`nil?`/`inspect`/`to_s`/`to_a` receiver, an `if`/`unless` predicate, or a local
whose every read is already nil-safe (`cr_all_reads_nil_safe`).

Measured: **8 PASS / 131 REFUSED**, i.e. exactly the target's REFUSED→PASS and
nothing else — none of the five exposures is claimed (their find values flow
into `klass(...)`/`.node`/`k === x`).

## Verdict

Landed attempt 2. `detect` maps to `find`; `block < 0` and `argc != 1` keep the
refusal. Manifest delta: one program. Gate green (agree=177). Counts expected
at HEAD 2,669 PASS / DIFF 38 / BUILDFAIL 138 / REFUSED 6,312.

## Named residuals (not this rung)

- `int_nil_boxing_at_poly_boundary` needs the out-of-range array READ (and the
  nil-extension store) model: `a[5]`/`a[9]` at 4 sites plus
  `out << a[5]`.
- `find_block_poly_array` needs the nilable-local assertion model for a find
  result bound to a local (`r = ...find; r.node`), which would raise
  `NilAssertionError` instead of Ruby's NoMethodError on a miss.
- `poly_dispatch_reader_unbox`/`case_eq_class_value`/`hash_int_key_nullable_nil`
  need the emitted-union member / boxed-element dispatch model.

## Next-item probe (measured, not landed): `reduce(&:sym)` / a block form

`cr_enum_passthrough` maps `inject` -> `reduce` but NOT `reduce` itself, so a
desugared `__enum_reduce__N` with a block refuses. `test/symbol_reduce_user_method`
refuses at exactly one site, line 45 `orders.reduce(&:plus)` (whys count 1).

Probe: `if (CR_ENUM_IS("inject") || CR_ENUM_IS("reduce")) { "reduce" }` gated
to Array/obj-array/Range. The target then emits (unsupported=0), builds, and
its stdout is byte-identical to CRuby (7 lines, no diff). Reverted for this
turn (one item per turn); it is the NEXT block.
