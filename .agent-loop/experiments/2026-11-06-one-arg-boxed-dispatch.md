# One-argument boxed dispatch, boxed Integer readers, and boxed comparisons

(iteration 775, 2026-11-06)

## Item

The boxed-dispatch cluster: `test_poly_dispatch_hash_param_variant`
(`undefined method 'walk' for an instance of SpBox(Branch)` at run time), plus
the `sum`/`sort` seams behind it.

## Measurement

`cr_emit_sp_box_send_overload` generated per-class arms only for ZERO-argument
public methods, so a boxed receiver's `walk(table)` fell to the generic
`sp_box_send` that raises. With a one-argument arm in place, two more seams
surfaced: a boxed `.length` reached `sp_send_any`, which only understood
`SpObject` raws (a boxed String raised at run time), and `sp_cmp_any` had no
`SpValue` pair (the program's `sort` raised "comparison of SpValue with SpValue
failed"). The latter two are additive runtime gaps.

## Change

- `cr_emit_sp_box_send_overload` also emits one-argument arms for a method with
  exactly one REQUIRED positional parameter whose analyzer type has a box→value
  spelling: the scalar unbox functions (`sp_unbox_i/f/s/b/sym`), a user class
  (`sp_unbox_as(args[0], Class)`), or the poly containers
  (`Array(SpValue)` / `Hash(K, SpValue)`). Each arm checks `args.size`, and when
  a class has any one-arg arm the zero-arg arms check `args.empty?` themselves
  (the old global guard stays for all-zero-arg classes, so most existing
  programs emit byte-identically).
- The boxed `length`/`size`/`bytesize`/`ord` call is unboxed to Int64
  (`sp_unbox_i(...)`) unless a program method of that name exists; `sp_send_any`
  answers those readers for a boxed String/Symbol raw.
- `sp_cmp_any` unwraps `SpValue` operands to their raw values before the kind
  dispatch.

## Result

Manifest delta 227 programs (the per-class dispatch function gains arms), ALL
re-run: `test_poly_dispatch_hash_param_variant` BUILDFAIL->**PASS**,
byte-identical to CRuby (the walk dispatch, the sum's Integer accumulation, the
sorted boxed keys); the other 226 held their statuses. No PASS regression, no
new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows,
ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,684 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 233 / REFUSED 7,208**.
