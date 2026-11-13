# Baseline restore: `test/concat_self_alias_snapshot` PASS→BUILDFAIL (iteration 954)

## What the driver reported

Run `20261112-215256` (full corpus at the iteration-956 HEAD):

```
REGRESSION  test_concat_self_alias_snapshot: PASS -> BUILDFAIL
crystal-corpus-gate: FAIL (1846 PASS baselined, 1 regressions)
```

## Which step broke it

`test/crystal_emission_manifest.txt` for the program, per commit:

| commit | iteration | emit hash |
| --- | --- | --- |
| `dd1f18e6e` (HEAD) | 956 | `294fa74f…` |
| `36a503bdf` | 955 | `294fa74f…` |
| `9eff133e9` | 954 | `294fa74f…` |
| `58da7adc3` | 953 | `38f74452…` |

so the emission moved at iteration 954 (the elementwise `Array#<=>` rung), which
introduced `cr_scan_self_hold_arrays`. The run before it (`20261112-160724`,
emit `38f74452…`) had the program PASS.

## The measured cause

The program holds arrays into themselves (`a.concat(a, a)`, `x.concat(y, x, y)`).
Iteration 954's scan pins such a local into `g->self_hold_arrays` and the
binding then emits `sp_boxed_arr(...)`, so the local really is
`Array(SpValue)` — but `cr_recv_pin_kind` does not consult that set, and the
multi-argument `concat` arm chose its helper from `cr_recv_pin_kind`:

```crystal
b = sp_boxed_arr([1_i64])
c = sp_concat_n(b, b, [3_i64], b)     # r : Array(SpValue), args include Array(Int64)
```

```
Error: expected argument #1 to 'Pointer(SpValue)#copy_from' to be
       Pointer(SpValue), not (Pointer(Int64) | Pointer(SpValue))
```

`sp_concat_n`'s `r.concat(x)` cannot take the union the splat gives it. The
emitter already has the right helper — `sp_concat_n_any(r : Array(SpValue),
*args)` snapshots every argument and appends each element BOXED, in place,
answering the receiver (it is the `pinned` branch of the same arm).

## Hand patch, then the fix

Hand-patching the two mixed sites to `sp_concat_n_any` (and adding the helper)
is byte-identical to `test/concat_self_alias_snapshot.rb.expected`:

```
[1, 2, 1, 2, 1, 2]  [1, 1, 3, 1]  ["x", "x", "x"]  "ababab"  "xxyx"  [1, 2, 1, 2]  [1, "a", 1, "a", 1, "a"]
```

Landed as one predicate, `cr_recv_is_self_hold_boxed` (a local in
`self_hold_arrays` whose single write passes `cr_self_hold_value_ok`, i.e. the
binding really took `sp_boxed_arr`), OR-ed into the concat arm's `pinned`
decision. Nothing else changed.

## Blast radius

The manifest delta is exactly ONE program, `test_concat_self_alias_snapshot`
(now PASS again, byte-identical). The 180 corpus programs whose source mentions
`.concat(` re-ran: 34 PASS / 9 BUILDFAIL / 137 REFUSED with **0 PASS
regressions** (two baseline-BUILDFAIL rows there are stale and were already
PASS at HEAD). Gate green.

## Residual (reached by no corpus program)

Only the multi-argument `concat` arm asks `cr_recv_is_self_hold_boxed`. Every
other `cr_recv_pin_kind` consumer (element reads, element stores, the
push/insert family) still treats a self-holding local as an ordinary array, so
a program that reads an element of a self-holding local after the store keeps
the old spelling. Making `cr_recv_pin_kind` answer for `self_hold_arrays` would
fix that class at once but moves every one of its consumers; it is the next
step if such a program appears.
