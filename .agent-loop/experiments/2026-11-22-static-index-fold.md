# 2026-11-22 — the statically out-of-range element read folds to nil (phase n45)

## Hypothesis

Ruby's `Array#[]` answers `nil` for an index outside `[-size, size)`; Crystal's
raises `Index out of bounds`. The emitter already spells the read `a[i]?` where
it knows the use is nil-tolerant (`g->nil_ok`, a guarded/printed read, a method
tail whose callers hold nil), so the eight baselINED DIFFs that crash say the
gap is exactly the **nil-intolerant** use. If the receiver's LENGTH is statically
known and the index is a literal integer outside the range, the read is a
VALUE — Ruby's `nil` — and folding it to `nil` changes no slot type. Iteration
592 measured that the alternative (making such a read `T?`) regresses four
PASSes, so a fold, not a widening.

## Discriminator first (no source change)

```sh
for p in 'p [1,2,3][9]' 'a=[1,2,3]; p a[9]' 'a=[1,2,3]; p a[-9]' \
         'a=Array.new(3); p a[9]' 'a=[1,2,3]; p a[3]'; do ... emit/build/run, diff vs ruby
done
```

Every one of those ALREADY agrees with CRuby (the emitter emits `a[-9_i64]?`),
so the fold is not needed where the use is nil-tolerant — confirming the gate
`!g->nil_ok`. The 7 named target programs were run through the corpus harness
(`~/.cache/n45/r1/results.txt`): all 7 DIFF, matching the baseline.

## Hand-patch measurements (before writing the emitter arm)

| program | patch | result |
|---|---|---|
| `tail_ivar_write_nullable_number` | `p(b.load([1_i64, 2_i64][5_i64]))` → `p(b.load(nil))` (both rows) | **builds, byte-identical to CRuby** |
| `array_concat_typed_nil_operand` | `x = rows[2_i64]` → `x = nil` | BUILDFAIL: no `Array(T)#concat` overload takes nil — its next seam, not this read |
| `hoisted_arg_keeps_nil` | `F.add(ys[1_i64], …)` → `F.add(nil, …)` | BUILDFAIL: `expected argument #1 to 'F.add' to be Int64, not Nil` |
| `call_plan_target_view` | fold | reveals an unrelated second seam: the emitter raises `NoMethodError: undefined method '===' for nil` for Ruby's `p(nil === nil)`, which prints `true` |

`loop_bounded_index_read` and `nested_while_shared_header` use a dynamic index
or a past-the-end STORE (the parked nil-extension write), so they are not this
item; `hoisted_store_clean_branch_still_clears_nil_bit` does not exist.

## The two proofs the arm needs

1. **Length**: an inline `NK_ArrayNode` receiver, or a local whose ONLY write is
   one (`cr_local_literal_array`, which already rejects a direct mutator), with
   no splat and every element `cr_fresh_pure` (the fold skips the literal's own
   evaluation, so a side effect must not be dropped).
2. **No escape**: `cr_local_literal_array`'s own comment admits that a call
   reaching the array through another name is invisible. Ruby mutates an Array
   through EVERY name that holds it, and a growth can move the boundary — so
   `cr_local_array_escapes` scans the table for any mention of the local that is
   not "the receiver of a query method" (`[]`, `size`, `each`, `map`, …), and
   separately refuses when another local is bound from an expression that
   mentions it (`b = a.each_slice(2) { }` answers `a` in Ruby — iteration 887's
   gap-alias shape — and a store through `b` grows the measured array).

## Result of the first build (gate too wide)

`crystal_emission_manifest.sh check` over all 9,159 programs:

```
CHANGED  test_tail_ivar_write_nullable_number
CHANGED  test_hoisted_arg_keeps_nil
```

and the corpus harness over both: `PASS` and **`DIFF → BUILDFAIL`** — the nil
lands in `F.add(x : Int64, …)`. Trading a DIFF for a build error is not
progress, so the arm gained a third condition, `!cr_fold_nil_at_definite_param`:
through the parent map (`an_parent_map`, the idiom at `cr_enclosing_type_of`),
a read that is an element of an `ArgumentsNode` whose callee's parameter the
emitter spells with a DEFINITE type keeps today's spelling — that program's own
next seam is the nil-tolerant parameter (the parked model), not this read. An
unannotated parameter (Crystal types the instantiation from its call sites —
`b.load` is one) and an unresolved callee still take the fold.

## Final measurement

* manifest check: **exactly one CHANGED program**, `test_tail_ivar_write_nullable_number`;
* corpus harness over the delta: that program **DIFF → PASS**, byte-identical;
  `test_hoisted_arg_keeps_nil` back to its baseline DIFF, untouched;
* `bash scripts/crystal_agent_gate.sh`: **green** (`agree=130 refuse=17 diverge=0`),
  inventory clean at its 34 baseline rows (the target's row drops at the next adoption).

## Conclusion

Land it. The fold is worth +1 PASS today; the other seven crash programs need a
different fact each (a dynamic index, a growth STORE, a call-built receiver, a
definite parameter, or an unrelated `nil === nil` seam) and stay on the board.
The nine `Index out of bounds` DIFFs inside n44's parked rescue claim are
BOXED/ptr-array element reads, i.e. the nil-extension element model — this fold
does not reach them.
