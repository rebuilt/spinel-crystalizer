# A fresh-literal read of a HASH element casts to the literal's own type

(iteration 761, 2026-11-06)

## Item

The union-member frontier's `Hash|Int64#key` candidate, measured on
`test_exception_accessor_dispatch_same_name`. The program reads
`h = [{a: 1, b: 2}, 0][0]` and then `h.key(2)`, `h.invert`.

## Measurement

The emitter already casts a fresh-array-literal constant-index read to the
selected element's type when that element is a scalar, a user object, or a
class value (iterations 755/758). A selected HASH literal was left union-typed:
the analyzer calls a symbol-keyed hash poly (`TY_SYM_POLY_HASH`), so the local
`h` was `Hash(Symbol, Int64) | Int64` and every Hash arm (`key`, `invert`) had
no single receiver type. The naive widening -- allow any element whose
`cr_map_type` succeeds -- also cast selected ARRAY literals, which turns
`test_combination_each_spread_value` into a new DIFF (the concrete-array
`combination`/`permutation` `.each { }` value position is not modelled yet) and
loses that rung's gain.

## Change

- `cr_lit_hash_ty` infers the Crystal type of a hash literal whose keys AND
  values are all one concrete literal kind (`Hash(Symbol, Int64)` here), used
  only when the analyzer's kind does not map concretely.
- `cr_fresh_literal_elem_ty` casts the selected element for such a hash
  literal; a selected ARRAY literal is explicitly left uncast.

## Result

Manifest delta 2 programs, both re-run:

- `test_exception_accessor_dispatch_same_name` BUILDFAIL->**PASS**
  (`:b`, `{1=>:a, 2=>:b}`, `[:q, 3]`, `:q_inv`, `nil`, `"bad"`, `:q_cause`),
- `test_boxed_count_value` held BUILDFAIL.

No PASS regression, no new DIFF (the Array-literal cast was measured to create
one and is gated out). Full gate green (`JOBS=12`: manifest PASS, inventory
PASS at 32 rows, ledger agree=108 refuse=19 diverge=2) before a comment-only
cleanup; after the cleanup the regenerated manifest is byte-identical across all
9,159 programs and the fast gate is green. Counts at HEAD expected: **PASS
1,670 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 247 / REFUSED 7,208**.
