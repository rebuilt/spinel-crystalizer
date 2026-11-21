# 2026-11-21 — the `sp_store_any` container-store cluster (phase n29)

## Hypothesis

The five BUILDFAIL programs whose first Crystal error is `sp_store_any`'s
argument list (the largest coherent cluster of the 104 baseline BUILDFAILs,
`/tmp/opencode/exp/n28/triage.tsv`) are one root: the CARRIER is spelled from
the literal that first built it while a store hands it a value the element type
cannot hold. If the decision "this slot holds foreign kinds" is made where the
slot is CREATED, all five should close.

## Measurement — first error of each, at HEAD (5cb03dd00)

Emitted with `bin/spinel --target crystal`, built with
`crystal build --no-codegen` (work in `/tmp/opencode/exp/n29`):

| program | first error | reachable this turn? |
| --- | --- | --- |
| `issue_3157` | `sp_store_any` with types `Array(Array(SpValue)), Int64` | **yes** |
| `push_widens_through_boxed_and_sequence` | `sp_store_any` with types `Array(Int64), Array(Int64)` on `z = [[1], "s", {}][k]` | no |
| `poly_str_hash_keys_boxed` | `sp_store_any` with types `Array(Int64), String` on `ks = h.keys` (h is a union of hashes) | no |
| `poly_array_push_with_user_push` | `sp_store_any` arg #1 to be `Array(Int64)`, not `(Array(Int64) \| Array(String))` | no |
| `safe_nav_push_nil_array` | `sp_store_any` arg #2 to be `Array(Int64)`, not an 8-member union | no |

Four of the five have a **union CARRIER** (`Array(Int64) | Array(String)`,
`Array(String) | Array(Int64) | …`): no `sp_store_any` overload can take a
union, and no per-member `case` can be emitted because the emitter does not
know the emitted union's MEMBERS. That is the parked *emitted-union member
list* model (`BLOCKERS.md`), not a scan gap — measured, so it is not picked
again. Widening the union's literal elements does not help either: the carrier
stays a union and the call still has no overload.

The fifth, `test/issue_3157.rb`, is a definite carrier:

```ruby
def push_it(arr)   # un-annotated parameter
  arr << 5
end
c = Array.new(2) { [] }
push_it(c)         # Ruby: [[], [], 5]
p c
```

emitted as `c = Array.new(2_i64) do Array(SpValue).new end` → Crystal
`Array(Array(SpValue))`, and the callee's un-annotated parameter monomorphizes
onto it, so `arr << 5` has no overload.

## Probes

1. **The callee store is the widening evidence, not the local's own pushes.**
   `c = [[]]; push_it(c); p c` fails identically (so the existing
   `cr_find_pushed_elem`, which scans pushes whose receiver is the local, cannot
   see it either way — the store is inside the callee). n884's
   `cr_scan_array_store_boxing` already asks "does the callee store a foreign
   kind into its parameter?" but only for an `[]=` whose value is a callee
   PARAMETER and only for a literal ARGUMENT node.

2. **Hand-patch, boxed carrier at the creator** —
   `c = Array(SpValue).new(2_i64) { sp_box(Array(SpValue).new) }` builds and
   prints CRuby's exact three lines (`diff -u test/issue_3157.rb.expected`
   clean).

3. **Hand-patch, the existing fresh-copy helper instead** —
   `c = sp_boxed_arr(Array.new(2_i64) do Array(SpValue).new end)` also builds
   and is byte-identical. This is the form the emitter already uses for a
   self-holding local (n880/n910: the binding arm writes `sp_boxed_arr(<value>)`
   for a value nothing else holds), so the rungs `sp_boxed_arr`,
   `cr_pin_add_local` and the binding arm already exist; only the EVIDENCE is
   missing. `Array.new(n) { }` builds a fresh array, so copying it is invisible.

## Conclusion / design

Land the missing evidence only: a new pre-scan pairs a caller's fresh-array
slot (an array literal, or an `Array.new(n) { … }` call — the value the local's
ONE write builds) with a store in the CALLEE's body on that callee's parameter
(`<<`, `push`, `append`, `unshift`, `prepend`, `[]=`, `insert`) whose stored
value holds a container/scalar token the slot's elements do not. The callee's
parameter must be emitted un-annotated (or `Array(SpValue)`) — an annotated
`Array(Int64)` (which `setit`/`bump` in the same test have) keeps its spelling,
since widening there would break the call instead. The binding arm then writes
`sp_boxed_arr(<value>)`, exactly the self-hold rung's spelling.

The four union-carrier programs stay BUILDFAIL and the union-member model gets
its measured statement in BLOCKERS.

## Result (landed as phase n29)

The rung landed as designed: `cr_scan_callee_store_widening` + the
`c = sp_boxed_arr(<value>)` binding arm. `test_issue_3157` BUILDFAIL -> PASS,
byte-identical to CRuby (`[0, 99, 2, 3]` / `[1, 11, 21]` / `[[], [], 5]`); the
manifest delta is EXACTLY that one row (2,310 emitted / 6,849 refused unchanged),
and the seven programs that already emit `sp_boxed_arr` re-ran 7/7 PASS
(`iter_bound_evaluated_once` was already PASS at n910 -- it is a canary, not a
gain). Gate green: agree=129 refuse=16 diverge=0.

## Disproof of the remaining cheap slice

`test_poly_str_hash_keys_boxed` was the last candidate for a scan-side fix (a
local whose ONE write is a builtin array-building call, `ks = h.keys`, plus a
foreign `<<`). Hand patch of the emitted `.cr`, adding the gated
`sp_boxed_arr` overloads and rewriting the binding:

    ks = sp_boxed_arr(h.keys())
    # Error: expected argument #1 to 'sp_boxed_arr' to be Array(Int64) or
    #        Array(SpValue), not (Array(Int64) | Array(SpValue) | Array(String))

`h.keys` on the boxed-hash union answers a UNION of arrays, and Crystal does not
dispatch a `forall T` restriction over a union argument. The same wall explains
the other three survivors (their `sp_store_any` operand #1 or #2 is a union).
So the whole cluster is the emitted-union member list; no scan gate reaches it.
A widening gated on "local bound from a builtin array call + any later push" was
rejected on the way: the element type of `keys`/`values`/`to_a` is not statically
known for a POLY receiver, so the gate would fire on every program that binds
such a local and pushes a same-kind element, changing its `.class` rendering --
a divergence risk, not a widening.
