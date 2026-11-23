# 2026-11-23 — `values_at` on a union receiver (phase n58)

## Item

`test/boxed_respond_to_size_values_at.rb` is a BUILDFAIL. Emit + build at HEAD
(`f9b9d1a58`):

```
bin/spinel --target crystal test/boxed_respond_to_size_values_at.rb -S > /tmp/exp/vat/prog.cr
crystal build -o prog.bin /tmp/exp/vat/prog.cr
In prog.cr:1868:18
 1868 | p([true, true, a.values_at(1_i64)])
Error: undefined method 'values_at' for String (compile-time type is (Array(Int64) | String))
```

`a = [[1, 2], "s"][0]` emits the mixed-literal read uncast, so its Crystal type
is the union `Array(Int64) | String`; the emitter's existing Array arm at
`values_at` is gated on `ty_is_array(comp_ntype(recv)) || cr_recv_pin_kind(recv)
== 1`, neither of which is true for `TY_POLY`, so the call falls through to the
plain `.values_at(...)` spelling. The other two lines already fold:
`p([true, true, sp_len_any(i, "size")])` and `p([false, false])`. The program's
`.expected` is

```
[true, true, 8]
[true, true, [2]]
[false, false]
```

so this one line is the whole obstacle.

## Hypothesis

One more member of the `sp_*_any` run-time kind-dispatch family: bind the
receiver once, and answer Ruby's `values_at` for the Array member and Ruby's
`NoMethodError` for every other member.

## Probe 1 — the shape compiles and answers CRuby

`/tmp/exp/vat/probe.cr`: `sp_values_at_any(x, *idx)` with
`if x.is_a?(Array) then sp_arr_values_at(x, *idx) else raise … end`.

```
$ crystal run probe.cr
[true, true, [2]]
[nil]
undefined method 'values_at' for an instance of String
```

CRuby for the same three lines: `[2]`, `[nil]` (out-of-range pads nil), and
`undefined method 'values_at' for an instance of String`. The `raise` arm is
`NoReturn`, so the method's inferred type is the Array arm's `Array(T?)` — one
concrete answer per call site, which is what the print argument needs.

## Probe 2 — an OVERLOAD pair does NOT work

The temptation is the `sp_mul_any` style (`Array(T)` overload + generic raising
overload). That is wrong here: Crystal resolves an overload against the union
type as a whole, and `Array(Int64) | String` is not a subtype of `Array(T)`, so
it would pick the raising arm and print the wrong answer. The dispatch has to be
a run-time `is_a?`/`case` inside ONE method. (Probe 1 is that form.)

## Probe 3 — two Array members of different element kinds do NOT compile

```
a = [[1], ["s"]][0]        # Array(Array(Int32)) | Array(String)
sp_values_at_any(a, 0)
Error: no overload matches 'sp_arr_values_at' with types (Array(Int32) | Array(String)), Int32
```

`is_a?(Array)` narrows a union of Arrays only to the union of Arrays, which is
not one `forall T` instantiation. So the gate must require the mixed literal to
have EXACTLY ONE distinct array element kind. A `Hash` member is excluded for a
different reason: Ruby's `Hash#values_at` answers the value list, which the
Array-only helper would raise for — a wrong answer, so those stay refused by
the build error they have today.

## Gate decided

Fire `sp_values_at_any` only when

- the call is `values_at` with no block and a receiver,
- `cr_value_emitted_union(g, recv)` (the union is a mixed array-literal read,
  directly or through a single-write local),
- the literal behind the read has ≥1 array element, exactly ONE distinct array
  `TyKind`, and NO hash element (probes 1 and 3),
- the program defines no `values_at` of its own.

Ordering: placed AFTER the concrete-array arm, so a definite `Array` receiver
keeps its existing `sp_arr_values_at` spelling and only the union moves.

## Result

Landed as phase n58. Manifest delta and the subset result are recorded in the
commit message and `docs/internals/crystal-backend.md`.
