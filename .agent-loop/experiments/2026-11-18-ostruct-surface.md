# OpenStruct surface: rendering, setter, keyword constructor, to_h, freeze

Iteration 36. Item from the handoff: "the remaining OpenStruct surface"
(`to_h` + `each_pair` + `inspect`/`to_s`), measured hand-patched FIRST.

## Hypothesis / questions

1. Does extending the named-refusal surface (`to_h`, `inspect`, `to_s`) alone
   move any corpus program to PASS?
2. `to_h` converts the String keys back to Symbols, and Crystal cannot intern a
   Symbol from a run-time String. Is a statically collected key set enough?

## Measurement 1 -- which OpenStruct programs' FIRST obstacle is the surface?

```
for k in <the 39 OpenStruct programs>; do SPINEL_CRYSTAL_WHYS=1 bin/spinel \
    --target crystal test/$k.rb -S; done
grep -l "OpenStruct value" .agent-loop/corpus/20261118-025750/logs/*.emit
```

Result: **no** emit log (first-obstacle record) mentions the surface; four
programs mention it further down their refusal list. The largest shared
obstacle in the family was `a keyword-argument hash in a positional position`
(`OpenStruct.new(a: 1)` passes a Symbol-keyed Hash positionally) -- 25 of the
39 programs.

## Measurement 2 -- hand-patched pieces, program by program

* `issue_3270` needs `OpenStruct.new(a: 1, b: 2)` (keyword hash), a member
  SETTER `o.x = v` and `inspect`/`to_s` = `#<OpenStruct a=1, b="x">`.
  Hand-emitting those three made it byte-identical to CRuby.
* The setter is NOT translated today: `o.x = 1` emits `(o.x=(1_i64) 1_i64)`,
  a Crystal build error waiting behind the refusal.
* `ostruct_nil_union_to_h` (`to_h` + `.key?(:name)` + `h[:name]`) only needs
  the keyword constructor and `to_h`; its key set is the literal `{"name"}`, so
  a per-program Symbol `case` is enough.
* `issue_3272` needs `freeze`/`frozen?` on the table plus a frozen check in the
  write helper; it only rescues `FrozenError` and prints its own text, so the
  raise message does not matter.

## Result

All five pieces land (`keyword constructor`, `inspect`/`to_s`, member setter,
`to_h` on the static key set, `freeze`/`frozen?` + frozen write check):

| program | before | after |
|---|---|---|
| `class_named_like_open_struct` | REFUSED | PASS |
| `issue_3270` | REFUSED | PASS |
| `ostruct_nil_union_to_h` | REFUSED | PASS |
| `issue_3272` | REFUSED | PASS |

39-program OpenStruct subset: 6 PASS / 33 REFUSED -> **10 PASS / 0 DIFF / 0
BUILDFAIL / 29 REFUSED**.

## Correction found by the subset

The first version (keyword constructor + rendering + setter, no `to_h`) made
`boxed_openstruct_to_s` compile and DIVERGE: `x = [o, 0][0]` is not marked as
an OpenStruct (an index read), so `puts`/`p`/`format`/`join`/interpolation print
the backing `Hash`, not `#<OpenStruct ...>`. Cumulative `to_h` counts in
`ostruct_string_key_inspect` etc. also need the run-time Symbol interning the
language cannot do.

Fix: an OpenStruct value inside an ARRAY literal is a NAMED refusal (the
generic render of the element is what the model cannot carry); that program and
the rest of the container cases stay honestly refused. No baselined PASS stores
an OpenStruct in a container, so nothing regresses.

## Gating invariants kept

* `cr_scan_ostruct_keys` only sets `ostruct_keys_ok` when EVERY key site is a
  literal (constructor literal key list, literal `[]`/`[]=` key, identifier
  member read/setter). Otherwise `to_h` keeps the surface refusal.
* `sp_ostruct_sym` is a program-specific `case` over exactly those keys, so a
  run-time key that is not in the set is unreachable.
* `freeze`/`frozen?` go through the existing `SpFrz` identity registry, and
  `sp_ostruct_put` calls `SpFrz.check` -- so every OpenStruct program now emits
  the frozen model (manifest delta limited to `uses_openstruct` programs).
