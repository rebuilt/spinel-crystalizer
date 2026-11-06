# Zero-argument `count` on a union receiver (Ruby's per-kind answers)

(iteration 787, 2026-11-06)

## Item

`test_poly_string_count_object_count`
(`wrong number of arguments for 'Char#in_set?'`): a heterogeneous array
`[Foo.new, "hello", :sym, s, [1, 2]]` walked with `p x.count`.

## Measurement

CRuby's answers per kind (measured): `Foo#count` → `"foo count"`;
`"hello".count` with no argument → `ArgumentError` (arity);
`:sym.count` → the program's `Object#count` (`"object count"`);
`SpStr#count` → `ArgumentError`; `[1, 2].count` → 2. Crystal's union call
`x.count()` fails because `String#count` has no zero-argument form. Crystal
resolves a union argument against overloads PER MEMBER only when no fully
generic overload exists — a generic swallowed the union and re-checked
`String#count` (measured first).

## Change

A zero-argument `count` on a poly/union receiver (no user method of the name)
emits `sp_count0(recv)`. The helper has one overload per kind with CRuby's
measured behaviour — `String`/`SpStr` raise the arity ArgumentError, `Array` and
`Hash` answer their size, `Symbol` answers the program's `Object#count` when the
program defines one (else NoMethodError), and the scalar kinds raise
NoMethodError — plus one arm PER EMITTED USER CLASS (calling its own or
inherited `count`, or raising NoMethodError when it has none). There is no
fully generic overload, so Crystal dispatches the union member by member.

## Result

Manifest delta 2 programs, both re-run:
`test_poly_string_count_object_count` BUILDFAIL->**PASS**, byte-identical to
CRuby (`"foo count"`, `ArgumentError`, `"object count"`, `ArgumentError`, `2`);
`test_range_poly_elem_ends` held BUILDFAIL. No PASS regression, no new DIFF.
Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,703 / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 221 / REFUSED 7,196**.
