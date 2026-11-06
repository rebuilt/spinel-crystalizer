# `.first`/`.last` of a known-empty array literal is nil at emission time

(iteration 764, 2026-11-06)

## Item

The BUILDFAIL singleton `test_safe_nav_array_returning` (`undefined method
'keys' for SpValue`), the parked `#3461` shape.

## Measurement

`empty = []` is emitted `Array(SpValue).new` (the element type is unknown), so
`empty.first&.keys` emits `empty.first?.try { |v| v.keys }` and Crystal
type-checks the block body: `v` is `SpValue`, which has no `keys`, even though
the array is empty and the block can never run. Hand-patching that one line to
`p(nil)` built the program and made it byte-identical to CRuby, i.e. the rest of
the program already worked.

## Change

`cr_emit_call_special` folds zero-argument `first`/`last` to `nil` when the
receiver is either an inline empty ArrayNode or a local whose only write is an
empty array literal (`cr_local_literal_array`, which already refuses a local
indexed-into or structurally mutated in the same scope) and the literal has no
elements.

## Result

Manifest delta 3 programs, all re-run: `test_safe_nav_array_returning`
BUILDFAIL->**PASS**, byte-identical to CRuby; `test_array_first_last_empty` and
`test_string_alias_accessor_read` held PASS. No PASS regression, no new DIFF.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,675 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 243 / REFUSED 7,208**.

## Also measured (not landed)

A mutable-`SpStr` key read on a hash whose emitted keys are Strings misses
(`h[s.name]` answers nil where Ruby answers the value: Crystal's untyped
`Hash#[]?` hashes the SpStr identically but compares by identity). A runtime
`case key when SpStr then key.to_s else key end` at the read fixes the minimal
repro, but the manifest delta was ZERO corpus programs, so it was not landed as
a standalone step. It is the prerequisite for widening the local-literal cast to
plain-class elements (iteration 763's gate): that widening measured 3 more
gains (`poly_append_reader_no_args`, `poly_binop_arm_fills_default`,
`user_method_shared_builtin_name`) but exposed `test_poly_reader_box_key` as a
DIFF whose `node.name` key is read through a UNION receiver reader, which the
narrow key detection does not see; it also still dies on a boxed `equal?`.
