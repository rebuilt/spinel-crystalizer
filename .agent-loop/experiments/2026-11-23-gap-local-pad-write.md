# 2026-11-23 (iteration 31) — the nil-extension gap rung's LOCAL pad-WRITE half: measured and REVERTED

Item: the out-of-range / nil-extension element rung, WRITE half, as the handoff
named it — Ruby grows an Array on a store past the end and pads the hole with
`nil`, where Crystal's `Array(T)#[]=` raises `IndexError`. Named members:
`test_hoisted_arg_keeps_nil`, `test_loop_bounded_index_read`.

## Hypotheses (both falsified)

1. **Read hypothesis** — the gap model's read-admission tally refuses to widen
   a LOCAL because `cr_gap_read_ok` has no arm for a local's element read, so a
   local written past the end is never `Array(T?)`. A live read of the code says
   otherwise: the write path already widens a local with a `CR_ARR_GAP_ARRAYS`
   pre-pass, and the tally's *parameter* walk (`cr_gap_param_read_ok`,
   `src/codegen_crystal.c:6874`) already accepts every consumption form
   (`sp_arr_gap_store`'s index, `<<`/`push`/`unshift`, the nil and `==`
   predicate, a self-returning iterator receiver, an explicit `nil?`/`&&`/`||`).
   Only the LOCAL walk (`cr_gap_read_ok:6939`) was missing the last two, and
   `cr_scan_gap_arrays` never asks a local's reads anything at all — it widens
   on a lone literal-index store.
2. **Write hypothesis** — a `test/loop_bounded_index_read`-shaped program
   (`a = [1,2]; a[5] = 9; p a`) lands once the local widens.

## What was built (two patches, both reverted)

- **Patch A** (read admission): a `CR_GAP_WIDEN_LOCALS` side table set while
  scanning; `cr_gap_read_ok`'s `NK_LocalVariableReadNode` arm delegates to
  `cr_gap_param_read_ok` for a widened local, and the block-parameter walk
  recognises a widened local as the iterator receiver.
- **Patch B** (the write's consequence): an emit-side arm in
  `cr_emit_index_call` — a receiver that is exactly a `CR_ARR_GAP_ARRAYS` local
  read spells `[i]?` and, when the read is not nil-tolerant (`!nil_ok`,
  `!class_render`), appends `.not_nil!`, which is CRuby's `nil` for
  `i >= length` (verified against the oracle, and cheaper than widening the
  carrier on every read).

Both compile clean; `crystal_reject_test.sh` 199/199; the manifest delta is
**exactly four programs** out of 9,159.

## Measurement — subset (45 gap/pin/nil-flow programs, jobs 6)

| | before | after |
|---|---|---|
| verdicts | 33 PASS / 2 DIFF / 10 REFUSED (+ the rest unchanged) | **identical**, diff of the two `results.txt` is empty |

No gain anywhere in the gap/pin family. `test_hoisted_arg_keeps_nil` does not
change status at all (the emitter never widens `data` — its only write is a
hoisted argument expression, not a lone store).

## Measurement — the four changed programs (`/tmp/opencode/it31/d4`)

| program | baseline | after | cause |
|---|---|---|---|
| `test_empty_array_index_store_object` | PASS | **BUILDFAIL** | `banks = []` + `banks[0] = …` now emits `[] of Int64?` and `sp_arr_gap_store(banks, banks.size, …)` where `size` is `Int64` and both helper overloads take `Int32`. (The arm is not new: only the widened literal is.) |
| `test_int_array_array` | PASS | **BUILDFAIL** | `alphas : Array(Array(Int64)) = [] of Array(Int64)` + `alphas[1] = []` now widens to `Array(Array(Int64)?)`, so the later `alphas << [n]` is rejected: *expected argument #1 to `Array(Array(Int64))#<<` to be Array(Int64), not Nil*. Crystal binds `Array(T?)` to the element's own type, so a **container element type cannot carry Ruby's gap nil** — it needs a nil-filling `Array#[]=` helper, not a widening. |
| `test_int_elem_operand_order` | REFUSED | **DIFF** | The honest named refusal is replaced by a wrong answer: the four `a[i] op x` lines emit `.not_nil!`, so the raise is `NilAssertionError` (rendered `NilAssertionError`) where CRuby raises `NoMethodError: undefined method '+' for nil`. The program rescues `NoMethodError`/`TypeError`/…, so the arm changes. Its own refusal text already said "…whose reads cannot carry the nil Ruby pads the gap with". |
| `test_loop_bounded_index_read` | DIFF | DIFF | The two pad-WRITE sections (`gap`, `nested`) become byte-faithful — a real step — and the program then dies at `late[r]`: the **READ** half, on a receiver the gap model does not widen (`short[x]`, `two[w]` likewise). |

Conclusion: **revert.** Two baselined PASSes go BUILDFAIL, one honest refusal
becomes a DIFF (forbidden), and the target stays DIFF.

## What the measurement is worth (the two pieces that DO reach CRuby)

`test_int_elem_operand_order` was hand-patched
(`/tmp/opencode/it31/op/patched.cr`) into the faithful shape and run:

```
after     1, 2, 3          (unchanged)
arith     NoMethodError: undefined method '+' for nil     == CRuby
guarded   7, 7, TypeError: nil can't be coerced           == CRuby
zero      NilAssertionError                               != ZeroDivisionError: divided by 0
modulo    NilAssertionError                               != ZeroDivisionError: divided by 0
```

5 of 6 lines byte-identical. The two pieces:

1. `sp_nilint_op(<element read>?, <other operand>, "<op>")` at the OPERAND
   position instead of `.not_nil!` — the prelude helper already exists
   (`sp_nilint_op(x : Int64?, other : Int64, op : String) : Int64`, used today
   only by the nilable-ivar compound assignment; its nil arm raises Ruby's
   `NoMethodError: undefined method '+…' for nil`). Ruby evaluates operands
   first and Crystal evaluates call arguments left-to-right, so
   `a[5] + (1/0)` still raises through the ARGUMENT, which is exactly this
   program's point ("operand order").
2. Ruby's integer `/` and `%` text: `ZeroDivisionError: divided by 0` where
   Crystal says `Division by zero`. The class name already maps
   (`sp_class_of_exc` → `ZeroDivisionError`); only the message is wrong, and the
   C backend already spells it `sp_raise_cls("ZeroDivisionError", "divided by 0")`.
   No corpus program prints the text today (all ZeroDivisionError-mentioning
   programs are REFUSED except five PASS ones that don't print it), so this half
   also closes a **latent** divergence.

## Rules the next attempt must keep (from this turn's two regressions)

- Never widen the array carrier from a USE site, and never widen an **empty**
  literal, a **pinned** literal (`[] of T`), or a literal whose element type is
  itself a container.
- A read-site `.not_nil!` is not Ruby for a program that rescues: it is
  `NilAssertionError`. Claim such a read only where the raise is Ruby's own
  (`sp_nilint_op`, or a raise that names the method), or leave the refusal.
- `a.__send__(:[], i)` is not Ruby's `[]`; the emitter runs the method and Ruby
  answers `NoMethodError: private method '__send__'`. Refuse by name rather than
  emit it.
- The gap WRITE is only faithful together with the gap READ: `a[5] = 9` alone
  leaves `p a[3]` raising. `test_loop_bounded_index_read` is the proof.

Reproduce: `/tmp/opencode/it31/{list.txt,before,delta.names,d4}`,
`/tmp/opencode/it31/op/{probe.cr,patched.cr}`,
`bash scripts/crystal_agent_gate.sh > /tmp/opencode/it31/gate-revert.log`.
