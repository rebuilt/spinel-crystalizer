# 2026-10-25 — `at_exit` answers the Proc it registered

- Date: 2026-10-25 (iteration 37)
- Corpus key / file: `test_at_exit_returns_proc` (DIFF, core-semantics)
- Hypothesis: the Proc value model blocks this; measure the actual need.
- Cheapest discriminating test: emit/build/diff the target, then probe a
  block-capturing helper in Crystal.

## Evidence

Emitted `v001 = at_exit() do nil end`; Crystal's `at_exit` returns nil, Ruby
returns the registered Proc, and the program prints `v001.class`. The value is
used only for `.class` (routed through `sp_class_of`, whose generic
`sp_ruby_class_name` strips a Proc's type arguments and spells `Proc`), so a
full first-class-Proc value model is not needed for this row:

```crystal
def sp_at_exit_register(&block : -> T) : Proc(T) forall T
  at_exit { block.call; nil }
  block
end
```

Probed: `v.class.name` is `"Proc(Nil)"` → `sp_ruby_class_name` → `Proc`, and a
block returning a value still types (`Proc(Int32)`).

## Change

A receiverless `at_exit` with a block and no arguments emits
`sp_at_exit_register do … end` (helper appended only when used). The helper
registers the block with Crystal's `at_exit` and returns it as the Proc Ruby
would.

## Result

- Target: DIFF → **PASS** (`Proc`).
- Manifest changed for 8 at_exit/warn programs. All were re-run: the six
  baselined PASSes stay PASS, `test_at_exit_hook_raises_and_exits` stays
  EXITDIFF, and the target is the one gain.
- 8-file subset: 7 PASS, 1 EXITDIFF (unchanged).

## Follow-up

The Proc is still not a first-class `SpValue`: storing one in a poly slot or
passing it to a widened parameter remains refused/unmodelled. This row only
needed the return value's identity.
