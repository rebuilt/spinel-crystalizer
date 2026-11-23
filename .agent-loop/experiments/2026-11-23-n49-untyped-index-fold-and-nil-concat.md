# 2026-11-23 — phase n49: the out-of-range fold on the call-plan receiver, and Ruby's `concat(nil)` TypeError

Date: 2026-11-23 (loop iteration; HEAD `3db4ea26b`, phase n48 adopted)

## Item

`## NEXT` Item 3 — the statically-out-of-range element read rung (iteration n45
landed the typed-receiver form: `ty_is_array(comp_ntype(recv))` + a literal
index past a literal length folds to `nil`). The two `fixable`-shaped members
left in that family:

- `test_call_plan_target_view` — DIFF: `[...][9]` on a receiver the analyzer
  types through the CALL PLAN (`comp_ntype` answers the `TY_UNTYPED` sentinel
  `1000000`, so `ty_is_array(rt)` is false and the whole `[]` array block,
  including the n45 fold, is skipped) — so the read kept Crystal's raising
  `[]` where Ruby answers nil.
- `test_array_concat_typed_nil_operand` — DIFF: `a.concat(x)` with
  `x = rows[0][2]` (past the end) — needs the fold AND Ruby's conversion error.

## Experiment A — why the fold did not fire (hypothesis + proof)

Hypothesis: the fold's `ty_is_array(rt)` gate is the only blocker, and the
local-literal length proof is itself the proof that this is an Array.

Probe (temporary `fprintf` in the emitter, keyed `dbgN`, plus the emitted file):

```
bin/spinel --target crystal test/call_plan_target_view.rb -S
  -> [dbgN] id=897 rt=1000000 argc=1 name=[] k=111 a0k=82 len_ok=1 len=3
```

`rt=1000000` confirms the sentinel; `len_ok=1` confirms
`cr_static_array_len` already proves the length through the local. Three
sub-blockers had to be cleared, each measured:

1. `cr_local_array_escapes("row")` answered 1 (refusing the proof) because it
   treated ANY same-named local write as an escape. The scope-local walk found
   an unrelated `row` in the `Array#map` block (Prism's block parameter is
   block-scoped, not a parent of that read — `dbgS` said
   `same=0 self=42 blk=42`), and the global name-keyed `push_widened` /
   `box_write_locals` sets keyed on the name `row` found that block's own
   `a[row]` store and `row = a[row]` rebind. Fix: `cr_local_array_escapes`
   asks whether THE ARRAY flows out (a store into the name, or the name as the
   VALUE being assigned — `cr_read_is_name` looks through a parenthesised
   body), so `x = a[row]` and `x = a.map {}` no longer count; the same walk is
   done through the local's own scope CHAIN rather than one scope.
2. `cr_static_array_len` required every inline element to be `cr_fresh_pure`.
   That is right for an INLINE literal the fold replaces (dropping
   `[foo, bar][5]` would drop two calls) and wrong for a local bound to a
   literal, where the assignment keeps the construction and the fold replaces
   only the READ. Fix: `from_local` skips the purity check (one caller).
3. The fold's guards then had to be re-read: the read of `row` IS "stored
   through" (`a[row]`), but that store targets the index, not the read — only a
   store whose VALUE is this node counts (verified against
   `cr_index_read_stored_through`'s body). `cr_fold_nil_at_definite_param` is
   still claimed here (the local write, not the read, is the parent of the
   value-position `p row`), so the guard stays.

Result: one new arm, mirroring the typed fold's guards, fired with `rt` the
sentinel — `p row` emits `nil` — and `test_call_plan_target_view` builds and
answers CRuby byte-identically.

## Experiment B — `a.concat(nil)` (CRuby vs Crystal)

```
$ ruby -e 'begin; [1].concat(nil); rescue => e; p [e.class, e.message]; end'
[TypeError, "no implicit conversion of nil into Array"]
$ ruby -e 'begin; [1].freeze.concat(nil); rescue => e; p [e.class, e.message]; end'
[FrozenError, "can't modify frozen Array: [1]"]      # frozen check FIRST
$ crystal run p1.cr                                  # /tmp/exp/n49b/p1.cr
Error: expected argument #1 to 'Array(Int64)#concat' to be Enumerable(T)
       or Indexable(T), not Nil                      # a BUILD error, not an answer
```

So the conversion must be modelled, and the frozen check must stay outside it.
`arr.concat((raise TypeError.new(msg)))` also compiles (a `NoReturn`
argument), but reusing the gated `sp_nil_arg(v, text)` keeps one spelling for
Ruby's conversion TypeError and puts the raise in the ARGUMENT position, which
is also where Ruby raises it. `a.concat(x)` with `x` a plain uninitialised
local (Ruby's nil) still compiles — Crystal infers the local's Nil type, which
is the build error above, so no existing PASS passes an uninitialised local.

Gate: the emitter must PROVE the argument is nil (`cr_arg_is_nil_value`: a
literal nil, a parenthesised one, or a local whose single write is nil or an
out-of-range literal-index read) — not merely "may be nil" — because Crystal's
own form simply does not compile for a real Array-vs-Nil disagreement. The
receiver gate is `ty_is_array || ty_is_obj_array` plus
`!cr_user_method_ok(...)`, so a program's own `#concat` keeps its dispatch.

## Result

- Manifest delta: exactly **3** programs (`9,159 / 2,329 emitted / 6,830 refused`):
  - `test_call_plan_target_view` DIFF→**PASS** (byte-identical, exit 0),
  - `test_array_concat_typed_nil_operand` DIFF→**PASS** (byte-identical, exit 0;
    the three frozen lines keep `SpFrz.check(a).concat(sp_nil_arg(...))` so
    FrozenError wins over the TypeError, as CRuby does),
  - `test_nilclass_bool_ops_conversions` re-emits and stays **BUILDFAIL** on
    `undefined method '&' for Nil` — the Complex/bool-op seams iteration 895
    parked. No status move, so no wrong answer introduced.
- Subset corpus run `/tmp/n49corpus` (3 programs): PASS 2, BUILDFAIL 1, **0
  regressions, 0 new DIFF**.
- `scripts/crystal_agent_gate.sh`: **green** (agree=131 refuse=17 diverge=0,
  inventory ok, manifest matches).
- HEAD now measures **PASS 2,191 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 104 /
  REFUSED 6,830**. The two inventory rows
  `test_call_plan_target_view` and `test_array_concat_typed_nil_operand` are
  KEPT until the next adoption (the committed baseline still calls them DIFF);
  the adoption drops both, leaving 32 rows.

## Conclusion / debt

- The remaining members of the item are NOT folds: `loop_bounded_index_read`,
  `nested_while_shared_header`, `array_nil_bit_after_shift_and_backtrack` use a
  dynamic index or a past-the-end STORE (the nil-extension WRITE/ELEMENT model),
  and the nine boxed/ptr-array `nil_elem_read`/`nil_elem_store` programs need
  the same model for a boxed carrier; `test_hoisted_arg_keeps_nil` needs the
  parked nil-tolerant-parameter model (iteration 885's trade-off). Those are the
  next item, and `experiments/2026-11-23-boxed-hash-key-p.patch` must land WITH
  that model, never before.
- One claim to re-test later: the fold's `!g->nil_ok` guard was dropped on the
  untyped path because a fold emits `nil` exactly where `[]?` would; if a
  future `nil_ok` distinction appears, revisit.
