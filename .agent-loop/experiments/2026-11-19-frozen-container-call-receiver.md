# 2026-11-19 — n5h: a mutator whose receiver IS `<container>.freeze`

## Hypothesis (from the driver's handoff)

The handoff named three single-veto programs — `test/array_fresh_frozen_push`,
`test/map_bang_fresh_receiver`, `test/issue_3002` — and claimed all three "BUILD
once the container-freeze claim is lifted", needing only Ruby's
`can't modify frozen Array/Hash: <inspect>` for the frozen container's mutators
(`<<`/`push`, `map!`, `merge!`, `delete`, `clear`, `[]=`).

## Experiment 1 — is the claim true? (it is not)

With a temporary force (`if (getenv("SPINEL_EXP_FZ")) g->uses_container_freeze = 1;`
at the end of `cr_scan_container_freeze`), each program was emitted, built and run:

| program | result with the claim forced |
| --- | --- |
| `test/issue_3002.rb` | builds, runs; ONE line differs: `[1].freeze << 2` printed `[1]` (a frozen Array mutated, unchecked) where CRuby raises |
| `test/map_bang_fresh_receiver.rb` | builds not — `sp_match_p(/\A\d/, s__bp46)`: "expected argument #2 to `sp_match_p` to be String, not `(Array(String \| Nil) \| String)`" |
| `test/array_fresh_frozen_push.rb` | now refuses outright on line 20: `a block with numbered parameters (_1, _2, ...)` — `_1` is outside the subset at large |

So only `test/issue_3002` is a single-veto program; the other two hide a second,
unrelated seam (a block-parameter union typing; numbered parameters). The force
was reverted.

The handoff's 16-program "container-freeze bucket" was re-censused: 6,879
refused programs, 159 whose whys mention `freeze`
(`/tmp/exp/n5h2/freezes.txt`), and the bucket's actual refusal text is
`method 'freeze' is not available on this receiver (...)` — the model is simply
off for the whole program. **Eight** programs have that message as their ONLY
distinct obstacle.

## Experiment 2 — what does the frozen `[1].freeze << 2` need?

The refusal is not the mutator: `cr_scan_container_freeze` sets
`uses_container_freeze` only when every container mutator in the program is
_claimable_, and `cr_frz_static_array_mutator` proves the receiver frozen with
`cr_recv_static_frozen_container`, which is **local-only** ("every write of the
name in the read's own scope is `<container>.freeze`"). A receiver spelled as
the `freeze` CALL is invisible to it, so the `<<` vetoes the claim, the model
stays off, and the `freeze` call itself refuses.

Two more facts measured on the way:

- Crystal 1.21 has **no `freeze` at all** on these values (`probe.cr`:
  `undefined method 'freeze' for Array(Int32)`), which is why the emitter already
  translates `x.freeze` into `SpFrz.freeze(x)` and why a `.freeze` receiver can
  never be emitted verbatim.
- The message the existing arm builds reads the receiver **three times**
  (`raise_frz(recv, "...#{class_name(recv)}...#{recv.inspect}...")`). For a
  literal that is harmless, for `a.dup.freeze << 2` it would run `a.dup` three
  times, so the receiver must be bound once. `(a; b; c)` IS valid Crystal (a
  parenthesised expression sequence — `x = (__t = a; __t << 1; 3)` builds), and
  the arm already uses that shape for the arguments, so a leading
  `__spfzN = <recv>; ` binding costs nothing.

## Change

`src/codegen_crystal.c`:

- new `cr_expr_is_frozen_call(g, node)` — the node is a zero-argument,
  block-less `freeze` call whose own receiver's analyzer type passes
  `cr_container_freeze_ty`;
- `cr_frz_static_array_mutator` now accepts EITHER proof (the tracked local, or
  the frozen call). It is read by both the scan and the emitter, so the claim
  and the spelling move together;
- the emit arm binds a receiver that is not a plain local/ivar read into
  `__spfzN` (new tiny helper `cr_frz_raise_recv`), so the receiver's own
  expression runs once. A local or ivar receiver keeps the exact previous
  spelling, which is why the manifest moves for one program only.

## Result

`bin/spinel --target crystal test/issue_3002.rb` emits

```
(__spfz1 = SpFrz.freeze([1_i64]); 2_i64;
 SpFrz.raise_frz(__spfz1, "can't modify frozen #{sp_ruby_class_name(__spfz1)}: #{__spfz1.inspect}"))
```

and runs byte-identical to CRuby (`true`, `[1]`, `["x"]`, `FrozenError`) —
**1 REFUSED → PASS**. Manifest delta is exactly that one row (2,280 → 2,281
emitted / 9,159); no other emitted program changed and no program newly emits,
so there is no exposure and no new DIFF. Gate green: agree=129 refuse=16
diverge=0, inventory clean at 32 rows.

## Bucket after n5h (measured with the new binary)

Six programs are single-veto on the `freeze` refusal, and the reason each one is
still refused is a mutator on some OTHER, non-frozen container — the whole-program
claim fails because `unchecked` counts every container mutator:

| program | vetoing shape |
| --- | --- |
| `test/array_concat_shared_operands.rb` | `e.shift` |
| `test/begin_rescue_array_body.rb` | `"x".freeze` + a String `<<` |
| `test/map_bang_fresh_receiver.rb` | `map!` on fresh arrays |
| `test/poly_slice_bang_recv_root.rb` | `slice!`, `shift`, `pop` on a POLY receiver |
| `test/rbs_hash_return_box.rb` | `}.freeze` (Hash, model off) |
| `test/struct_block_constant_init.rb` | `}.freeze` inside a `Struct.new` block (refused on purpose: `cr_inside_struct_new_block`) |

That table is the next item's census.
