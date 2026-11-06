# A fresh-literal read at a constant index casts CLASS-VALUE elements
(iteration 758, 2026-11-06)

## Item

The union-member frontier: `test_members_reopened_builtin_cmethod`
(`[Room.new(7), Room, 0][1].members`, a union with the Struct's metaclass).

## Measurement

`[Room.new(7), Room, 0][1]` is statically `Room.class`, but the read kept the
literal's union `(Int64 | Room | Room.class)`, so `.members` (the Struct's
`self.members`) had no arm. The element is not side-effect-free (`Room.new(7)`),
so the pure-fold cannot drop it; the constant-index CAST is exact regardless
(index proven in range) and already handled user objects.

## Change

`cr_fresh_literal_elem_ty` casts a `TY_CLASS` element to the metaclass its
constant names: `<emitted class>.class`. The selected element's expression is
peeled through parentheses to find the constant.

## Result

Manifest delta exactly ONE program: `test_members_reopened_builtin_cmethod`
BUILDFAIL→**PASS**, byte-identical to CRuby. No PASS regression, no new DIFF.
Gate green (manifest PASS, inventory PASS at 32 rows, ledger agree=108
refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,666 / DIFF 32 /
EXITDIFF 2 / BUILDFAIL 250 / REFUSED 7,209**.
