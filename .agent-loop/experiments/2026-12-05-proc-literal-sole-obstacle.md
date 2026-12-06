# 2026-12-05 — `proc { }` as the sole obstacle: what the 36 programs really need (phase n289)

Hypothesis (from the n288 handoff): `method 'proc' is not in the Crystal subset` is
the ONLY obstacle for 36 corpus programs, so claiming `proc` for the shapes the Proc
value model already covers is a wide, cheap gain.

**Census.** Re-emitted all 9,159 programs with the current binary under
`SPINEL_CRYSTAL_WHYS=1` (`/tmp/opencode/why/logs/<key>.log`). 6,306 refuse, 2,030 of
them naming one obstacle only. Sole-obstacle histogram: `method 'X' not in the
Crystal subset` 453 overall, the exception-class catch mapping 218, a poly/unknown
IVAR type 187, **lambda/proc 83**, pattern matching 81, 64-bit overflow 67,
immutable-String `<<` 56, a poly receiver that yields a value 43, a keyword hash in a
positional position 41, a class VALUE 37, multi-assign with a non-local target 36, a
class-body statement 35, SplatNode 31, `super` with no grandparent 20, `Fiber.new`
19, a generic-name class 17, `class << obj` 16, `&blk` 16. Of the 83, **36 name the
`proc` call itself** (`/tmp/opencode/proc/sole.txt`) — the largest single-method-name
bucket (`Complex` 27, a class-`class` read 24, `method` 19 = the parked Method value,
`ffi_func` 18 = out of scope, `define_method` 10 = needs an analyzer scope).

**The blanket pin, measured and rejected.** A temporary build-time switch
(`SPINEL_PROC_ALL=1`, forcing `cr_scan_proc_literals` to pin every receiverless
`proc`/`lambda` literal; reverted) moved 6 of the 36: 4 became PASS and **3 became
NEW DIFFs** — `int_unbox_nil_sentinel`, `proc_return_nested_ensure`,
`string_param_mutate_byref` — all the mutable-String shared handle or a
`return`-through-`ensure` crossing. A shape gate that admits nothing those three need
keeps them REFUSED, so the claim stays per-shape.

**The blocker this phase fixes.** `cr_proc_local_uses_ok` ended with
`if (writes) return 0;`, written when `pr = proc { }` was the only slot shape worth
admitting. The idiomatic nil-initialized slot —

```ruby
pr = nil
pr = proc { |x| x + 1 } if cond      # or: pr = proc { ... }
p pr.call(3)
```

— therefore refused, even though every read of `pr` is a `.call`, which the emitter
already spells `sp_nil_recv(pr, "call").call(...)`: Ruby's exact
`NoMethodError: undefined method 'call' for nil`. Micro-programs
(`/tmp/exp/procmicro/m1..m4.rb`, each emitting and answering CRuby's `1` with the
landed binary): `m1` no init, `m2` the nil init (the shape this phase adds), `m3` a
second local bound from the pinned one, `m4` a `.call`-rooted chain (`pr.call.abs`) —
i.e. the reads still have to be `.call` positions; what changed is only that a write
of a literal `nil` no longer counts as a re-binding. A second write of any other
value still refuses, because the slot would then hold two different Proc values.

**Why the rest stays refused.** After the fix, the same re-emission leaves 34 of the
36 refusing on `proc` alone (25 with exactly one obstacle in total):

- 17 have proc/lambda PARAMETER shapes the value model cannot spell — rest, optional
  or destructured parameters (they reach `cr_proc_params`'s named refusal as soon as
  the literal is pinned, which is why the blanket pin emits nothing for them).
- ~7 have no `.call` site whose argument types could type the block parameters — the
  parked Proc-VALUE model.
- 2 put `return` at the top level, which the emitter refuses on its own.
- the remaining few sit on separate rungs: the mutable-String shared handle
  (`string_handle_nil_local_tap`, `string_param_mutate_byref`), a capture-mutation
  cell (`proc_cell_capture_marked`, `lambda_capture_mutated_in_block`), `&proc` as a
  block argument (`string_upcase_nonascii_utf8`, `block_arg_paren_sequence_proc`),
  and boxed/poly dispatch (`poly_proc_aref`, `proc_poly_slot_object_arg_user_call`).

**Crystal semantics probed** (`/tmp/exp/procmicro/n*.cr`): `Proc(Int32, Int32).new {
|x| next x + 1 }` builds and answers 4 (block semantics, so `next` is fine in a
`Proc.new`-style body), while a lambda's `return` — `->{ return 9 }` — answers 9
*from the defining method* both when called directly and through a stored copy. Ruby's
`proc { return }` instead returns from the **caller's** live frame and raises
`LocalJumpError` once that frame is gone, so it is not the same value and
`cr_proc_lit_block`'s named refusal for `Return`/`Break`/`Next`/`Yield`/`Super`/
`Redo`/`Retry` stays — the landed arm inherits it, because the scan asks
`cr_proc_lit_block` before it consults the local gate.

**Landed.** The nil-write allowance in `cr_proc_local_uses_ok` (12 lines). The
emission manifest delta is exactly two programs, both NEW-EMIT → REFUSED→PASS
(`test/inlined_param_cell_binding`, `test/rescue_binding_captured_local`), each
byte-identical to live CRuby in the corpus harness. 0 PASS regressions — an unclaimed
`proc` call refuses the whole program, so no baselined PASS can be re-emitted — and 0
new DIFF. Gate green: agree=178, refuse=18, diverge=0; manifest 2,855 emitted /
6,304 refused.
