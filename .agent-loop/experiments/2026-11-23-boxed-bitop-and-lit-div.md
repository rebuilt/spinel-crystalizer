# 2026-11-23 — phase n57: Ruby's Integer bit ops, bit read and truncating `/` on the boxed value

## Item

The largest remaining BUILDFAIL member of the boxed-value family:

```
test/bundle_classd_19.rb   Error: expected index be an Int32 or Range(Int32, Int32),
                                    not Int64             (a[8])
                           undefined method '|' for SpValue   (a[8] | b[8])
```

`same_page?(a, b)` is called with `[addr, 0]` and `[addr | FLAG, "x"]`, so the
analyzer widens its parameters to POLY and the emitter spells them unannotated
— Crystal monomorphizes each instantiation and the two sites answer `Int64` and
`SpValue`. The read half already works (iteration 712's element cast), so the
program died at the bitwise `|` on the boxed value and, one step later, at
`a[8] / 3` — Ruby answers Integer division, Crystal's `/` answers a Float.

## Hypotheses

1. `SpValue` can carry Ruby's `Integer#|`, `#&`, `#^`, `#[]` (bit read) in the
   **unconditional prelude**, so both instantiations and any other boxed site
   get the same concrete answer. A gated `sp_bor_any` helper was rejected: the
   emitter cannot see that an *un-annotated* parameter instantiates to
   `SpValue`, so a gate keyed on the analyzer type would miss exactly the
   `a[8] | b[8]` inside `same_page?`.
2. The `/` question is an emitter question: `cr_expr_ty` types the nested
   literal read `a[8]` by the *selected literal* (`TY_INT`), while the emitted
   expression is the union read plus an `as` cast, so the existing
   `rt == TY_INT || rt == TY_BIGINT` test does not fire for it.

## Probes

CRuby 4.0.9 answers (probe in `/tmp/exp/n57/probe.rb`), which the helpers
reproduce:

| shape | CRuby 4.0.9 |
| --- | --- |
| `6 \| 1`, `-6 \| 1`, `6 & 3`, `-1 & 12`, `5 ^ 1`, `5 ^ 0` | `7 -5 2 12 4 5` |
| `true \| 1`, `true & nil`, `nil & 1`, `true ^ 1`, `false ^ 0` | `true false false false true` (the total boolean answer) |
| `300 / 3` | `100` (Integer, not `100.0`) |
| `8[3]`, `8[2]`, `-8[64]`, `8[63]`, `8[-1]`, `8[2.7]` | `1 0 1 0 0 0` (negative index → 0, index ≥ word → 1 for a negative Integer, Float index truncates) |
| `5 \| 2.0`, `5 & 2.7`, `5 \| -1.0/0` | `TypeError: 2.0 / 2.7 / -Infinity can't be coerced into Integer` — **Ruby does not coerce a Float**; the value's `inspect` is the message's subject |
| `5 \| true`, `5 \| nil`, `5 \| :a` | `TypeError: true / nil / :a can't be coerced into Integer` |
| `5.0 \| 1`, `2.5 ^ 1` | `NoMethodError: undefined method '\|' / '^' for an instance of Float` (Ruby removed `Float#&|^` in 2.4) |
| `5 \| "s"` | `TypeError: String can't be coerced into Integer` |

An earlier note for this item claimed Ruby coerced a Float operand (`1 | 2.0`
→ `3`); the probe says otherwise, and the helper matches the probe.

Hypothesis 1 was proven before touching the runtime: the emitted `.cr` was
hand-patched (`/tmp/exp/n57/patch.py` → `patched2.cr`), built, and its stdout
was **byte-identical to CRuby's** (`diff -u ref.out got.out` clean).

Hypothesis 2 was proven by emitting the program with each arm in turn: with the
runtime helpers only, the build reached `a[8] / 3` and printed `100.0`; with the
`cr_nested_lit_read_is_int` disjunct the emission reads
`… not_nil![2_i64] // 3_i64` and the answer is `100`.

## Result

- `src/crystal_runtime.h` (unconditional prelude): `SpValue` gains `|`, `&`,
  `^` (a `SpValue` and a `SpValue::Raw` overload each) through a new
  `sp_scalar_bitop`, its `[]` gains the `when Int64 then sp_int_aref(v,
  sp_aref_index(i))` arm, and the new `sp_int_aref` / `sp_aref_index` /
  `sp_bit_operand_text` helpers render Ruby's `TypeError` text.
- `src/codegen_crystal.c`: `cr_nested_lit_read_is_int` (a fresh array-literal
  read, inline or through a single-write local, selecting an INTEGER literal)
  joins the `/` arm's integer test. It is deliberately restricted to `/`:
  `7 % 2` and `7 * 2` already answer Ruby's Integer on Crystal's `Int64`.
- `test/bundle_classd_19.rb` BUILDFAIL→PASS, byte-identical to CRuby.
- Manifest delta is every emitted program (2,329 of 9,159) because the helpers
  are unconditional — reviewed: only the hash column changes, the emitted /
  refused lists are identical. Precedent: iterations 866 and 886.
- Targeted subset (the target, `test_poly_arithmetic_invalid_raises` and the
  eight gap/pin canaries): 10/10 PASS. Gate: refusal PASS, manifest ok,
  inventory ok (30 rows), ledger `agree=131 refuse=17 diverge=0`.

## Findings worth keeping

- Crystal has **no `TypeError` constant**, so the coercion raises are
  `ArgumentError` carrying Ruby's exact message text — the convention the
  prelude already uses (`sp_str_chr_of`, `sp_clamp_any`).
- The prelude names `sp_int_aref`, `sp_scalar_bitop`, `sp_aref_index`,
  `sp_bit_operand_text` collide with no corpus program (grepped), so a
  whole-prelude addition cannot shadow anything.
- `SpValue` previously had no `&`/`|`/`^`/`[]`(Int64) at all, so no baselined
  PASS could have compiled one: the new methods can only turn a BUILDFAIL into
  something else. To be sure the *emitter* change (not the prelude) touches no
  baselined PASS, the emission body (everything after the prelude) of every
  emitted program was diffed between HEAD's binary and this one; the only
  programs whose body differs are those the `/` arm reaches.
