# A nilable-Integer `case` and a nil-tolerant method-tail Array read

Date: 2026-11-10 (iteration 891)
Frontier item: `test_case_nilable_int_subject` (BUILDFAIL at the baseline), the
next bounded singleton named by the driver's HANDOFF.

## Measurement

```
bin/spinel --target crystal test/case_nilable_int_subject.rb -S   # emits fine
crystal build --release -o prog.bin prog.cr
  range.cr:280:32: Error: undefined method '>=' for Nil
  (compile-time type is (Int64 | Nil))
```

The subject is `@op`, declared `@op : Int64?` (the constructor writes nil). The
integer-only `case`s (`step`, `step_stmt`, `no_else`) compile: `0_i64 === nil`
is false. Only the RANGE labels break, because Crystal's `Range#===` is
`includes?` -> `cover?` -> `value >= begin`, and `>=` does not exist on Nil.
CRuby disagrees with a raise: `(2..8) === nil` is **false** (probed), so a nil
subject matches no range.

`CR_DBG_CASE=1` (temporary) reported `kind=79 ty=3 nilivar=1` for all six case
subjects, i.e. `NK_InstanceVariableReadNode`, `TY_INT`, nilable ivar: the gate
`cr_recv_nilable_ivar` + `TY_INT`/`TY_BIGINT` is the exact shape.

With only the case lowered, the program COMPILES but crashes:
`Index out of bounds` from `def fetch(i); @code[i]; end` at `i = 7`/`100`.
Ruby answers nil for an out-of-range index, so the program needs a second piece:
a dynamic-index Array read whose answer is consumed nil-tolerantly.

## What was landed

1. `cr_emit_case`: when the subject is a nilable Integer and the case has a
   Range condition, the case is lowered to an if/elsif chain over one
   single-evaluation temp (`__spcnN`):
   - a range condition: `(<range>).includes?(__spcnN || 0_i64) && __spcnN.is_a?(Int64)`
     (the range expression is still evaluated first, as Ruby's condition
     expression is; the coalesced value keeps `includes?`'s element type
     concrete while the `is_a?` term carries Ruby's "nil matches no range");
   - a `nil` label: `__spcnN.nil?`;
   - anything else: `(<cond>) === __spcnN`.
   A program that reopens Integer with `>=`/`<=`/`>`/`<`/`<=>` keeps the native
   spelling (`cr_int_reopen_defines`), since the emitted membership would bypass
   that method.

2. `cr_scope_tail_read_nil_ok`: a dynamic-index Array read that is its method's
   TAIL emits `[]?` only when EVERY call site of that method stores the answer
   into a slot the emitter already declares nilable (`cr_store_target_nilable`:
   a `T?` ivar, or a local the nil analysis pinned). An unresolved same-named
   call whose receiver is poly/unknown, or a call site used any other way,
   keeps the concrete read.

## Trap measured and corrected

The first version also accepted a call whose parent is a `StatementsNode` (the
value "dropped"). That is wrong: a METHOD BODY is a `StatementsNode`, so a tail
call such as `def m = @n.n` counted as nil-tolerant and widened
`N#n = @vals[0]` to `[]?`. Two baselined PASSes then failed to build
(`test_append_through_reader_reached_twice`, `test_implicit_alloc_site_escape_layout`:
`undefined method '<<' for Nil`). The arm is removed; only a nilable STORE
target qualifies.

## Result

`test_case_nilable_int_subject` BUILDFAIL -> **PASS**, byte-identical stdout and
exit status to CRuby. Manifest delta is exactly that one program (all 9,159
programs re-emitted; the 5-program targeted subset reports 5 PASS, 0
regressions).

Counts at HEAD: **PASS 1,810 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 167 /
REFUSED 7,149**.
