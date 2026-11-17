# `$g << x` on the mutable-String global slot; the Float-Range index re-measured

Date: 2026-11-17 (loop iteration 13)

## 1. `test/float_range_index_boxed` — re-measured, still PARKED

The assigned item was its READ half. Command:

```sh
bin/spinel --target crystal test/float_range_index_boxed.rb -S > /tmp/exp/frib/prog.cr
crystal build --release -o prog.bin prog.cr
```

`rc=0` on emission, and the first build error is the READ half:

```
Error: expected argument #1 to 'Array(Int64)#[]?' to be Int, not (Float64 | Int32)
```

Hand-patching the five READ spellings to concrete Int ranges (`b[x]?`,
`sp_arr_values_at`, `sp_arr_at_1`, `sp_str_at_exact`, `sp_slice_bang_1`) moves
the error to the STORE line, exactly as the 2026-11-11 note predicted:

```
c[x] = [9_i64]
Error: expected argument #1 to 'Array(Int64)#[]=' to be Int or Range(B, E),
       not (Int64 | Range(Float64, Int64))
```

Patching the store too exposes a THIRD read seam the handoff did not name: the
poly-receiver reads `sp_nil_recv(y, "[]")[r]` with `r = 0.5..1.5` fail with the
same `Float64 | Int32` range-end error.

So the read half is (a) not one seam (typed array, four slice helpers, and the
poly/union receiver) and (b) a no-gain prerequisite: the program needs the STORE
(`c[x] = [9]` with an `Int | Range` index, i.e. a heterogeneous element slot)
to pass. Nothing landed; the program stays in BLOCKERS (`2026-11-11` row), which
already names the boxed-container / emitted-union-member model as its unblock.

## 2. The fallback slice that DID move status: `$g << x`

The fallback item was the immutable-String mutator model; the handoff's first
slice was a `cr_glob_spstr_recv` gate widening for a global written `||=`/`op=`
or one that may hold a plain String. Measured first:

```sh
grep -rnE '\$[A-Za-z_][A-Za-z0-9_]* *\|\|= *\+"' test/*.rb   # one hit
grep -nE '\$(g|s|kept)[^A-Za-z0-9_]* *<<' test/*.rb
```

- `||=` on a String global has ONE corpus hit (`test/string_nil_conditional_assignment.rb`),
  and that program refuses earlier on a LOCAL `||=` (`LocalVariableOrWriteNode`),
  so the `||=` widening is corpus-dead (`test_glob` probe: the slot gate is
  never reached).
- A global that may hold a plain String and is shovelled does exist
  (`test/string_return_fresh_after_handle_read`: `$kept = s` in a `tap`, then
  `$kept << "y"`), but the faithful spelling is a WRITE-BACK
  (`SpGlob.kept = ...`), which is only sound when no other name aliases the
  String. That is the parked value model, not a gate widening.

What WAS missing is narrower and purely additive: `cr_emit_glob_str_mutator`
claimed only the eight zero-argument mutators (`upcase!`, `downcase!`, ...) for
a global whose slot `cr_glob_spstr_recv` proves is always the shared `SpStr`
handle — `<<` was not among them, so `$s = +"a"; $s << "b"` refused:

```
spinel-crystal-why: method '<<' is not available on this receiver
  (Crystal's String is immutable and has no <<; ...)
```

The fix is one arm: `sp_str_shovel(sp_glob_spstr(<read>, "<<"), <arg>)`, the
same pair the `String | SpStr` parameter arm already uses (so an Integer
argument is Ruby's CODEPOINT, not its decimal text, and the answer is the
receiver as Ruby's mutator is).

Measured delta: the manifest changes on EXACTLY four programs, all in the
`scan`-subject family whose remaining refusal was the global `<<`:

```
test/scan_global_subject_mutated_in_block   REFUSED -> PASS
test/scan_subject_interp_to_s_in_block      REFUSED -> PASS
test/scan_subject_join_to_s_in_block        REFUSED -> PASS
test/scan_subject_coerce_in_block           REFUSED -> BUILDFAIL (exposure)
```

The exposure's next seam is unrelated to the rung: `1 + o` where `o` is a user
object whose `coerce` returns `[x, 1]` (`Int64#+ given O`), recorded here and in
BLOCKERS.

Probe: `/tmp/exp/g2/p.rb` (`$s = +"a"; $s << "b"; p $s`) emits
`sp_str_shovel(sp_glob_spstr(SpGlob.s, "<<"), "b")` and prints `"ab"`.
