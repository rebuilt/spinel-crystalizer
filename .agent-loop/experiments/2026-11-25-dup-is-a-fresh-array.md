# 2026-11-25 — `x.dup` is a fresh array too (iteration 83, n111)

## The two programs the handoff carried

Both were re-verified at HEAD (`4ec981b31`) before spending the turn, per the
standing rule that an adopted run's BUILDFAIL rows can be stale verdicts. Both are
still build errors, each with EXACTLY ONE error, and both errors come from
Crystal's own `Array#concat` body (`(@buffer + index).copy_from(other.to_unsafe,
other.size)` — there is no `copy_from` in either emitted file):

```
array_concat_boxed_into_nilable_number  Error: expected argument #1 to 'Pointer(Int64)#copy_from'
                                        to be Pointer(Int64) or Pointer(NoReturn), not Pointer(Int64 | Nil)
array_fresh_frozen_push                 Error: expected argument #1 to 'Pointer(String)#copy_from'
                                        to be Pointer(NoReturn) or Pointer(String), not Pointer(Int64 | Symbol)
```

## Program 1 is the parked parameter-widening rung

`def feed(into, bytes); into.concat(bytes); end` is emitted ONCE with the
call-site pin `def feed(into : Array(Int64), bytes)`; the site
`feed(a, [3_i64, nil])` passes `Array(Int64 | Nil)`. Ruby widens `a` in place —
`Array(Int64)` cannot hold nil, so the fix is not at the call: the callee's
parameter annotation, the caller's `a = [1, 2]` slot AND the argument all have to
move to the boxed carrier, and `into.concat(bytes)` then reaches the existing
`sp_concat_any(a : Array(SpValue), b : Array(T))`. Three coordinated sites = the
parked boxed-container/parameter-widening blocker (iterations 537, 607, 884).
Not this turn's step.

## Program 2 is one line

Its frozen lines are all handled (`(<freeze temp>; <args>; SpFrz.raise_frz(...))`
never calls `concat`), and its non-frozen foreign-kind stores already route
through the iteration-880 helpers:

```crystal
p(sp_concat_boxed(SpFrz.check(sp_ruby_split("a b", nil)), [1_i64]))              # split.concat([1])      OK
p(SpFrz.check(sp_ruby_split("a b", nil).dup()).concat([1_i64, :x]))              # split.dup.concat([1,:x]) <- the error
p(sp_push_boxed(SpFrz.check(sp_ruby_split("a b", nil)), 1_i64))                  # split << 1              OK
```

`cr_recv_is_fresh_array` lists the names that BUILD a fresh array (`split`,
`chars`, `map`, `to_a`, `values`, …) and `dup` is missing. Ruby's `Array#dup`
returns a copy nothing else holds, so the same reasoning applies exactly: the
call site may copy it into the boxed carrier instead of widening the typed array
in place. (`clone` deliberately does NOT join the list — Ruby copies the frozen
bit through `clone`, so boxing the copy could drop a FrozenError the emitter has
no other way to see.)

Hand-patch (`p2.cr`, one line):

```
- p(SpFrz.check(sp_ruby_split("a b", nil).dup()).concat([1_i64, :x]))
+ p(sp_concat_boxed(SpFrz.check(sp_ruby_split("a b", nil).dup()), [1_i64, :x]))
```

`crystal build --release` succeeds and the binary is BYTE-IDENTICAL to the local
CRuby 4.0.9 over all fourteen lines. `cr_arr_elem_token` needs no change: the
analyzer types `split.dup` `TY_STR_ARRAY`, so the receiver token is `String` and
the argument's `Int64 | Symbol` is foreign, which is what `cr_fresh_widen_boxed`
asks for.

## Landing (phase n111)

`"dup"` added to `cr_recv_is_fresh_array`'s list (the program-defined-`dup` case
is already handled by the `cr_any_method_named` branch above it); `clone` left
out on the frozen-bit argument.

| measure | result |
| --- | --- |
| emitted file vs the hand-patch | byte-identical (`diff -q` SAME) |
| `crystal build --release` | ok, runs rc 0 |
| stdout vs live CRuby 4.0.9 | BYTE-IDENTICAL, all 14 lines |
| emission manifest delta | exactly 1 program (`test_array_fresh_frozen_push`) |
| corpus re-run of the delta | BUILDFAIL → **PASS** |
| full gate | green; ledger agree=132 refuse=17 diverge=0 (unchanged) |
| inventory | clean, 33 rows, 0 fixable (no row owed) |
| HEAD expectation | 2,293 PASS / DIFF 33 / EXITDIFF 2 / BUILDFAIL 95 / REFUSED 6,736 |

A program's own `dup` is answered by the `cr_any_method_named` branch ahead of
the list, so the change cannot claim a user-defined `dup`; `dup` on a String or
a hash is inert here because `cr_arr_elem_token` answers NULL for a non-array,
and `cr_fresh_widen_boxed` requires a known receiver token.
