# An empty `[]` returned beside a method's object-array tail takes that class

(iteration 772, 2026-11-06)

## Item

`test_poly_str_delete_chain` (`undefined method 'name' for SpValue`): a
`Texture.load_all` that answers `[]` early and a two-element texture array at
its tail.

## Measurement

The early `return [] unless data` emitted `Array(SpValue).new` (the empty
literal's element type is unknown), while the method's tail is
`[parse_texture(...), parse_texture(...)]` of `Texture`. Crystal then types the
method's return as `Array(SpValue) | Array(Texture)`, the caller's `.each` block
binds the element as `SpValue`, and `t.name` has no receiver type. Hand-patching
the empty return to `Array(Texture).new` built the program and made it
byte-identical to CRuby. The analyzer's return pin gives nothing here
(`cur_meth->ret` is TY_POLY_ARRAY, `ret_oa_pin`/`ret_poly_array_pin` are 0), so
the class must come from the tail literal.

## Change

`cr_ret_empty_array_class` recognises an empty ArrayNode that is a `return`
argument (parent ArgumentsNode under a ReturnNode) in the enclosing method whose
BODY TAIL is a non-empty ArrayNode with every element the same user class, and
answers that class. The empty-literal emission spells `Array(<class>).new` for
it (after the parameter/comp-type attempts, before the `Array(SpValue)` fallback).

## Result

Manifest delta 2 programs, both re-run: `test_poly_str_delete_chain`
BUILDFAIL->**PASS**, byte-identical to CRuby (including the nil-stripping
`delete`/`upcase`/`map(&:name)` chain); `test_poly_dispatch_hash_param_variant`
held BUILDFAIL (its remaining seam is one-argument boxed dispatch). No PASS
regression, no new DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at
32 rows, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS
1,682 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 235 / REFUSED 7,208**.

## Also measured (not landed)

A boxed `.length`/`.size` call whose answer is an Integer can be unboxed
(`sp_unbox_i(sp_send_any(...))`) so a later arithmetic/sum sees Int64; the
change altered only `test_poly_dispatch_hash_param_variant` (still BUILDFAIL —
its `walk(table)` needs one-argument boxed dispatch), so it was reverted.
