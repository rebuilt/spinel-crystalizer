# The `String.new` mutable rung — third attempt, measured and reverted

Date: 2026-11-01 (iteration 457). Frontier: the remaining cheap DIFF rows are
exhausted; `test_i1027` is the parked `String.new` rung (iterations 446 and 447).

## What was tried (all of it measured)

Piece A — zero-argument `String.new` emits `SpStr.new("")` (iteration 446's
measurement: two DIFF→PASS on its own, two DIFF→BUILDFAIL degradations).

Piece B — a parameter that only FORWARDS the buffer
(`def body_into(io); frag_into(io); end`) is marked `String | SpStr` by a
backward pass in `cr_scan_spstr_params`: when the callee parameter is already
marked and the argument is a PARAMETER read of the caller, mark the caller's
parameter. `cr_callee_scope` cannot resolve a module singleton method reached
through its constant (`Page.body_into`), so a same-name fallback branch was
needed. **This piece works**: `test_byref_param_name_group` then builds and is
byte-identical.

Piece C — the `Array(SpStr)` local pin. The declaration of an empty-literal
local whose pushes are mutable Strings is decided by
`(all_arrays && et != TY_STRBUF) ? cr_map_type : cr_array_elem_type`, and
`cr_map_type(TY_STRBUF)` is `"String"`. Mapping `TY_STRBUF` to `SpStr` in
`cr_array_elem_type` alone does NOT move the declaration, because the push
scan answers `et = TY_STRBUF` *and* `all_arrays` is true — i.e. the declaration
takes the `cr_map_type` branch. A debug build confirmed `et = TY_STRBUF`.

Measured steps with A + B + C variants:

```
A + B                          : 5 gains, 0 PASS regressions,
                                 test_mutable_str_into_str_array DIFF->BUILDFAIL
A + B + C (element map only)   : 5 gains, 11 PASS->BUILDFAIL
                                 (every one is `Array(SpStr) << String`)
A + B + C + wrap-fix           : 5 gains, 0 PASS regressions,
                                 test_mutable_str_into_str_array still BUILDFAIL
                                 (its declaration stays Array(String))
```

The 11 reverted PASSes are all the same shape: a local whose pushes include
mutable Strings is declared `Array(SpStr)`, and a later plain-String push then
has no overload; `cr_recv_is_spstr_array` was extended to detect such locals so
the existing `SpStr.wrap(...)` push arm fires, which removed those 11
regressions but still did not move the target's declaration.

## Conclusion

Reverted entirely (no source change, no PASS move): the remaining piece is the
declaration branch itself (`cr_map_type` for an "array-only" pin), and touching
`cr_map_type(TY_STRBUF) -> SpStr` is the global annotation spelling — a
manifest-wide change that a targeted subset cannot validate. The rung therefore
needs a loop-owned FULL corpus run, like the parked `Array(SpStr)` entry in
`BLOCKERS.md`, and the entry is updated with the new measured facts (piece B
works; the declaration branch is the blocker).

Measured and kept for the next attempt: `cr_scan_spstr_params`' transitive
marking and the `cr_recv_is_spstr_array` extension are both sound on their own
(0 PASS regressions), so they can land together with the declaration change.
