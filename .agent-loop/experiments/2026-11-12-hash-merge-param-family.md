# 2026-11-12 — a method that merges hash PARAMETERS emits one boxed carrier

Item: `test/update_typed_and_boxed_param_sources` (iteration 947, assigned at
946).

## The measured failure

```
$ bin/spinel --target crystal test/update_typed_and_boxed_param_sources.rb -S > prog.cr
$ crystal build --release -o prog.bin prog.cr
Error: Hash(String, String) can't be merged into Hash(String, Int64)
  at  p(two({ "a" => 1_i64 }, { "x" => "s" }, { "c" => 3_i64 }))
```

Emitted before the change:

```
def two(obj, a : Hash(String, String), b)
  obj.merge!(a).merge!(b)
end
def add(a : Hash(String, Int64), b)      # receiver is the boxed @h
  @h.update(a, b)                        # Crystal's update takes ONE hash
end
```

Three separate seams, all found by hand-patching the emitted `.cr` until it was
byte-identical to CRuby:

1. `a`'s annotation is the analyzer's *concrete* `Hash(String, String)`, while
   `obj`/`b` are poly (their call sites disagree, so they emit unannotated and
   Crystal monomorphizes them from the literal). Ruby widens the receiver's kinds
   from every argument, so the family must be one spelling both sides agree on.
2. The call sites' hash literals must be that same spelling (the hash is the
   same object: `Acc#add` mutates `@h` and the caller reads it afterwards).
3. `@h.update(a, b)` never took the merge! chain, because the chain arm is gated
   on `ty_is_hash(receiver static type)` and an ivar pinned to the boxed
   `Hash(SpValue, SpValue)` has static type `TY_POLY`.

Hand patch that was verified byte-identical to CRuby: every family parameter
annotated `: Hash(SpValue, SpValue)`, every call-site literal
`sp_hash_to_boxed({...})`, `@h.update(a, b)` → `@h.merge!(a).merge!(b)`.

A fourth, pre-existing bug surfaced under the patch: `@h = {}` in `initialize`
emitted `@h = sp_box(Hash(SpValue, SpValue).new)` — an `SpValue` stored into a
`Hash(SpValue, SpValue)` ivar — because the ivar write arm boxes any value whose
`cr_ivar_type` is poly, even when the value IS the carrier.

## What landed

* `cr_scan_merge_param_family` (a pre-pass): for a blockless `merge!`/`update`
  whose receiver is (a) a parameter of the enclosing scope, or (b) a value
  emitted as the boxed carrier (`cr_recv_hash_carrier`), the family is the
  receiver plus every argument that is a parameter of the same scope. It is
  registered in `poly_hash_params` ("scope@name") only when every family
  parameter's every READ is that merge's receiver or one of its arguments, and
  every visible call site hands something `cr_mark_hash_box` can box.
* `cr_param_is_poly_hash` + an arm in `cr_emit_param_ann` → `: Hash(SpValue, SpValue)`.
  A second loop boxes each call site's argument at a family position.
* The `update` → `merge!` chain arm now also claims a receiver emitted as the
  boxed carrier (`cr_recv_hash_carrier`, which falls back to the ivar write scan
  because the write arm has not registered its pin at scan time).
* The ivar write arm no longer boxes a value that itself pins the slot to a
  container carrier (`!klit`): the value is already spelled as the carrier.

## Measurement

Manifest delta is exactly three programs: the target, plus
`test_empty_hash_poly_keys` and `test_ordered_string_recv_byte_face_writeback`,
which are the same `@x = {}` / `@x = []` double-box bug (both were BUILDFAIL at
the baseline and are BUILDFAIL after, at their next seam: a poly dispatch taking
`Hash(SpValue, SpValue)` as an `SpValue`, and `@ended = seed` on an
`Array(SpValue)` slot).

A 529-program subset (`grep -l '\.update(\|merge!'` plus `grep -l '= {}'`) run
through `scripts/crystal_corpus.sh`: 82 PASS / 8 BUILDFAIL / 439 REFUSED, and
against `test/crystal_corpus_baseline.txt` **0 PASS regressions, 0 new DIFF**,
one BUILDFAIL→PASS (the target). `test_issue_3283` also reads PASS there but its
emission is unchanged, so it is iteration 942's gain, not this one.

`bash scripts/crystal_agent_gate.sh` → green (build, refusal gate, manifest,
inventory, difference ledger).

Counts at HEAD: **PASS 1,874 / DIFF 32 / BUILDFAIL 115 / REFUSED 7,136**.

## Residual (no corpus program)

* A merge whose RECEIVER is a parameter and whose argument is a hash LITERAL in
  the body (`def f(obj) = obj.update({a: 1})`) is not a family: the literal is
  emitted at its own concrete spelling and would need the same boxing decision
  at the call node.
* A family parameter that is ALSO read as something other than a merge operand
  keeps its concrete annotation by design (the gate), so such a method stays a
  build error.
