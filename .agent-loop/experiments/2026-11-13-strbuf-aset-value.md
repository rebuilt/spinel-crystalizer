# 2026-11-13 — `SpStr#[]=` answers the assigned value; `-@` result read through a local

Iteration 17 (loop iteration 968). Item from STATE `## NEXT`
(`string_conformance_batch6` residual of iterations 966–967).

## Hypothesis

Ruby's `String#[]=` answers the replacement in VALUE position for all three key
forms (`s[i]`, `s[start, len]`, `s[string]`, `s[range]`). Crystal's mutable
`SpStr#[]=` answers nil for the `(start, length)` overload and the underlying
`IO::Memory` for the String-key and Range overloads. Second half: `f = -s0;
f.frozen?` — `cr_str_frozen_static` proves the `-@` call frozen but does not
follow a LOCAL whose only write is that call.

## Probe

The emitted `.cr` of `test/string_conformance_batch6.rb` at HEAD 84687eb42
(refused at `f.frozen?`), reduced to the stores:

```
s = SpStr.wrap("hi"); p(sp_mut_aset(s, 0_i64, "Y"))   # "Y" (already right)
u = SpStr.wrap("hi"); p(u.[]=(0_i64, 2_i64, "AB"))    # nil      Ruby "AB"
w = SpStr.wrap("abc"); p(w["bc"] = "XY")              # IO::Memory Ruby "XY"
x = SpStr.wrap("abcd"); p(x[(1_i64..2_i64)] = "Z")    # IO::Memory Ruby "Z"
```

Hand-patch `/tmp/exp/asetval6/aset2.cr` with three `sp_mut_aset` overloads
(`(SpStr, Int, Int, v)`, `(SpStr, String, v)`, `(SpStr, Range, v)`) that perform
the store and answer `v`: `diff -u` against CRuby is empty (IDENTICAL).

Measured trap: in the Crystal emitter the `[]=` call on a mutable-String
receiver is claimed by `cr_emit_call_special`'s `cr_spstr_mutator` arm BEFORE
`cr_emit_index_call` is tried, so the wrapper belongs in that arm (the
`cr_emit_index_call` arms only see Array splice stores and `TY_STRBUF`-typed
receivers that are not read-tracked). A debug print at both entry points showed
the Array `[start, len] = [9]` store reaching `cr_emit_index_call` while the
SpStr store did not.

## Implementation

- `sp_mut_aset` gains the three overloads (appended only when `uses_mut_aset`).
- `cr_emit_call_special`'s mutator arm: a `[]=` with argc 3 on a
  `cr_read_is_spstr`/`cr_value_is_spstr` receiver always goes through the
  4-argument helper; `[]=` with argc 2 and a `TY_STRING`/`TY_RANGE` key goes
  through the 3-argument helper only in VALUE position (`g->cur_ctx.value`),
  so the statement form keeps the native spelling and the manifest delta stays
  to the programs that read the store's value.
- The same rule is mirrored in `cr_emit_index_call` (the `TY_STRBUF`-typed
  receiver path) so both store paths agree.
- `cr_str_frozen_static`: a local whose single write value is PROVABLY frozen
  (`cr_local_single_write_value` + a recursive `== 1`) answers `1`. Only the
  TRUE answer is followed; a guessed `false` keeps its `!g->has_freeze_call`
  guard in the other arms.

## Result

`prog.cr` regenerated and built; `diff -u ref.out got.out` is IDENTICAL for the
whole 21-line program (`p f.frozen?` prints `true`, the `-@` identity line
prints `false`, all four store forms print the assigned value). Manifest delta
is exactly the programs that emit the new arms (recorded in the commit); the
target is REFUSED→PASS.
