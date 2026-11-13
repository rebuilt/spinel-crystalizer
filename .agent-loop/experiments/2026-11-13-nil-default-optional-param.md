# A `= nil` optional parameter is emitted nilable

Iteration 19. Item: make an optional parameter whose default is literally
`nil` accept nil (`T?`), instead of emitting `h : String = nil`, which Crystal
rejects ("can't restrict Nil to String").

## Hypothesis

The declaration is broken only because the analyzer types the parameter from
what its body does with it (String when every VISIBLE call site passes a
String); a `= nil` default means nil can always be bound (any omitting call
site, including one through a class VALUE, which no call-site scan can see).
Emitting `T?` is Ruby's own type for the parameter, and the ivar it is stored
into already widens through `cr_param_is_nilable`.

## Experiment 1 -- the target's blockers

```
bin/spinel --target crystal test/class_value_new_optional_param.rb -S > prog.cr
crystal build -o prog.bin prog.cr
```

Result at HEAD: `1792:28 Error: can't restrict Nil to String`, exactly as the
handoff said. Hand-patching the three `h : String = nil` declarations to
`String?` (and `@h : String` to `String?` in `Plain`) moved the FIRST error to

```
1914 | k.new(u)
Error: wrong number of arguments for 'NoArgs.new' (given 1, expected 0)
```

Deleting the `NoArgs` class and its raise-probe from the hand-patched file made
the program build and print CRuby's answer for the other eight lines
(`"plain/x/nil"`, `"SUB/x/nil"`, ..., `"exact/x/y"`).

### Conclusion

The declaration is only the target's FIRST seam. `k.new(u)` on a Class VALUE is
emitted verbatim, so Crystal monomorphizes `mk1` per passed metaclass and the
`NoArgs` instantiation cannot accept one argument. That is the class-value
`.new` dispatch (an arm per candidate class with the constructor's arity, an
else arm raising), already parked in BLOCKERS as the class-object model; it is
NOT fixable by the parameter rule. The target therefore stays BUILDFAIL this
turn, with its seam moved.

## Experiment 2 -- what the parameter rule buys

Implemented `cr_scan_nil_default_params`: for every DefNode's optional
parameter whose default is `NK_NilNode`, mark it nilable unless the body uses it
as a non-nil-safe method RECEIVER without nil-testing it (`cr_body_uses_local_recv`
and `cr_body_tests_local`, the predicates iteration 885 already uses). The
`opt_nil_omit` refusal is gated off for a parameter the scan widened (it is
`T?` now, so the nil default is legal).

The emission manifest delta over all 9,159 programs is exactly 9 programs:

| program | before | after |
| --- | --- | --- |
| test_nil_default_param_widens_to_poly | REFUSED | **PASS** |
| test_nil_value_class_union | REFUSED | **PASS** |
| test_unless_return_path_hash | REFUSED | **PASS** |
| test_folded_ternary_arm_takes_result_type | PASS | PASS |
| test_poly_recv_map_join | PASS | PASS |
| test_class_value_new_optional_param | BUILDFAIL | BUILDFAIL (next seam: class-value `.new` arity) |
| test_byref_optional_param | REFUSED | BUILDFAIL (next seam: `SpStr#[]?`) |
| test_inlined_return_under_ensure | REFUSED | BUILDFAIL (next seam: `sp_store_any` Symbol) |
| test_masgn_param_target_widens | REFUSED | BUILDFAIL (next seam: `Int64#[]`) |

A 9-program corpus run reports 5 PASS / 4 BUILDFAIL, matching the table: **+3
PASS, 0 PASS regressions, 3 REFUSED→BUILDFAIL exposures** at each program's real
next obstacle.

## Conclusion

Land the parameter rule (+3 PASS), record the target's remaining seam, and keep
the three exposures as debt with their named next obstacle.
