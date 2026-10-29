# Global slots: one type decision for the declaration and the write (iteration 264)

## Question

The newest build-fail survey's `SpGlob.*=` cluster is 2 programs, but the run's
`.build` logs name 14 programs whose first error is the same shape:

```
expected argument #1 to 'SpGlob.log=' to be SpValue, not Array(SpValue)
expected argument #1 to 'SpGlob.explicit=' to be SpValue, not Nil
```

The SpGlob declaration falls back to `SpValue` whenever `cr_map_type` declines a
kind (a poly array/hash, nil, unknown), but the write/read sites box only when
`glob_types[gi] == TY_POLY`. The two tests disagree for exactly those kinds.
Second, `cr_scan_globals` kept the FIRST observed kind and only widened on a poly
observation, so `$n = nil; $n = 5` stayed `TY_NIL` instead of a nullable Integer.

## Probe

```sh
bin/spinel --target crystal test/global_nil_slot.rb -S   # built, then diverged:
#   @@n : SpValue; $n = 5 -> "expected Int, not SpValue"
```

After making the decision consistent (unify observed kinds; a slot with no
concrete spelling is the boxed `SpValue`; poly CONTAINERS keep a concrete
`Array(SpValue)`/`Hash(K, SpValue)` spelling so a push/index need no unbox):

- `test_global_nil_guard`, `test_global_nil_slot`, `test_issue_3263` PASS.
- `test_issue_3227_deep_return` built but DIFFed on `r.equal?($store[0])`: the
  element read is an `SpValue` and `sp_ident` answered false for a boxed
  operand. `sp_ident` now unboxes one boxed side (Ruby's `equal?` sees through
  the box); the program PASSes.
- The other 12 programs stay BUILDFAIL with a DIFFERENT first error (a boxed
  element `<<`, a class-object union, a String/SpStr slot), so nothing became a
  new DIFF.

## Measurement

Manifest delta is 31 programs: the 16 global ones plus 15 programs that emit
`sp_ident` (its text changed; its behaviour for unboxed operands is unchanged).
A targeted corpus run over exactly those 31 reports 14 PASS: the 10 baselined
PASSes among them all still PASS, and the 4 new ones are the BUILDFAIL->PASS
conversions above. 0 lost.

Expected at HEAD: **PASS 1,130**, DIFF 64, BUILDFAIL 319, REFUSED 6,424.
