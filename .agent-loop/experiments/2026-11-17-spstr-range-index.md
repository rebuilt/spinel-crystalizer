# A Range index read on a mutable `SpStr` (iteration 2)

## Question

`test_loop_size_hoist_mutators` (the sole exposure of the bang-mutator rung)
emits `s.replace(s[(1_i64..)])` and fails to build:

```
Error: expected argument #1 to 'SpStr#[]' to be Int, not Range(Int64, Nil)
Overloads are:
 - SpStr#[](i : Int)
```

`SpStr` (`src/crystal_runtime.h:528`) has only `[](i : Int)`, which answers
`to_s[i, 1]?`. The pair form (`s[1, 2]`) already routes through `sp_mut_slice`,
so only the Range read is missing.

## Probe: does Crystal's `String#[]?` agree with Ruby on every range shape?

24 range shapes and 13 `[start, len]` pair shapes, compared with CRuby 4.0.9
(`/tmp/exp/spstr_index/gen.rb` vs `gen.cr`): **0 mismatches**.

The pair form is *not* plain `String#[]?`: Crystal raises `ArgumentError:
Negative count` for a negative length where Ruby answers nil. The existing
`sp_mut_slice` helper already carries Ruby's rule (`nil` for `n < 0`, nil for a
start outside `[-size, size]`, `""` at exactly the size, the slice otherwise)
and was used unchanged.

## Where the emission actually happens

A first arm placed in `cr_emit_index_call` (next to the definite-String range
arm) never fired for the target. The receiver is an `SpStr` local, and
`cr_emit_call_special`'s "mutable SpStr answers the in-place mutators directly"
block claims `[]` (it is in `cr_spstr_mutator`) and emits a bare
`recv[arg]` — that is the `s[(1_i64..)]` byte. The fix therefore lives in that
inner `[]` branch, with a second arm left in `cr_emit_index_call` for the
`slice(1..2)` alias, which constructs an `[]` call directly and bypasses the
mutator block.

## Change

* `uses_str_range` gates a helper pair (String, SpStr and `String | SpStr`
  overloads) over Crystal's `String#[]?`.
* The mutator block's `[]` branch emits `sp_str_range(recv, arg)` for a Range
  argument.
* `cr_emit_index_call` emits the same helper for a `TY_STRBUF` /
  `cr_value_is_spstr` / `cr_read_is_spstr_param` receiver with a Range argument
  (the `slice` alias), appending `.not_nil!` where the read is nil-intolerant.

`SpStr` sits in the unconditional prelude, so the helper is behind its own
`uses_*` flag; adding the overload to the class would re-emit all 2,154
programs.

## Measured result

Manifest delta is **exactly one program** (`test_loop_size_hoist_mutators`,
hash-only): `REFUSED→BUILDFAIL` exposure → `BUILDFAIL→PASS`, byte-identical to
CRuby over its 20 output lines. It is the only corpus program whose emitted
`.cr` changes, so nothing else can move; the one-program subset through
`scripts/crystal_corpus.sh` reports PASS.

Probed separately (`t5.rb`): `s.slice(1..2)`, `s.slice(1...3)`, `s.slice(2..)`,
`s.slice(9..)` go through `sp_str_range`; `s.slice(0, 2)` and `s.slice(3, 4)`
keep `sp_mut_slice`; the emitted program agrees with CRuby.

Residual: a Range read used in a non-nil position (`s[1..2].size`) is typed
`String?`, so it is a build error just as the old plain spelling was — a
non-nil assertion there would turn Ruby's own `NoMethodError` on a nil slice
into a crash, so it is left as is.
