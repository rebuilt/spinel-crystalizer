# 2026-11-23 — the gap model ON a callee's Array parameter (phase n52)

Item: the `test/nested_while_shared_header` half n51 named — the growth store
happens inside a CALLEE, on its parameter, and the caller hands it an array
literal. Three sub-pieces, each with its own discriminating program, then the
whole rung landed behind a hand-patched probe.

## Piece 1 — is a literal argument retyped from the parameter annotation?

n51 recorded: "a call argument is retyped from the parameter annotation, so the
caller's literal needs no change". **Disproved.**

```cr
def show(a : Array(Int64?)); a[5] = nil; a.inspect; end
p show([1, 2, 3])                       # -> `nil` can't be assigned to Int64
p [1,2,3].each { |x| x }.to_a.inspect   # -> Array(Int64)
```

Crystal REFINES a `of T`-restricted block parameter to the ARGUMENT's element
type, so passing `[1,2,3]` through a `T?`-restricted hop still gives
`Array(Int64)`. The caller's literal must be `[1, 2, 3] of Int64?`. That makes
the call-site decision a property of the ARGUMENT expression (a fresh literal,
or a local whose only write is one) — `cr_arg_is_gap_array_param` — and it
reuses `cr_emit_gap_literal` with `nilable_elem = 1`.

## Piece 2 — where the nil-extension is PROVEN: the callee's own body

`cr_scan_gap_params` only asked the callee whether it MUTATES the parameter
(`cr_callee_stores_into_param`) and then required the caller's own slot to carry
the evidence. The missing direct case: a callee whose body stores past the
receiver's length. `cr_callee_param_gap_store(nt, cid, name, pos)` walks every
scope's method bodies by name (the style of `cr_callee_stores_into_param`) and
accepts an `[]=`/`store` whose receiver expression *emits the parameter itself*
(`cr_expr_emits_param` — an exact name match, so a shadowing block parameter
does not qualify) and whose index is a literal at/after the literal's own
length, or `size`/`length`/`count`.

## Piece 3 — the read side, and assert-vs-refuse

The local rule's first arm ("every read sits in a print argument") cannot serve
a parameter: a growing array is normally ITERATED, so those safe-surface reads
are reported unsafe, and a parameter body sees uses inside its own method plus
other scopes. `cr_callee_param_gap_reads_ok` walks the parameter's whole scope
with the admissible set: print/nil-predicate, safe send, receiver of a
nil-guarded call, `dup`, an `Array(T)`-incompatible store, an alias to a fresh
`[]`, and a concrete operator (`+ - * / % < <= > >= == != <=>`) on an element
read.

That last arm is an ASSERT, not a widening — `cr_emit_arr_read`'s new
`cr_recv_gap_param` arm emits `.not_nil!`. Discriminating reasoning, then the
probe that made it safe to land: a concrete op on nil raises `NoMethodError` in
Ruby and `NilAssertionError` in Crystal; both print to stderr and exit 1, and
`PASS` here compares stdout + exit status only. The hand-patched `.cr` proved
it: the target builds and prints CRuby's exact bytes. The arm cannot change a
program that agrees today — a value the model says may be nil cannot have a
correct Ruby answer through `+`.

Measured and rejected: reusing n51's general `cr_gap_read_ok` for the parameter
reads. It admits a direct `[x] << x`, so the widened declaration was asked to
hold a non-nil value (`no block given` / element-type errors) — the narrower
list keeps `test_hoisted_store_clears_nil_bit` and the target both correct.

## Landing result

All pieces landed. Emission delta is exactly TWO programs:
`test_nested_while_shared_header` (DIFF→**PASS**, byte-identical to CRuby,
verified against the hand-patched `.cr` first) and
`test_hoisted_store_clears_nil_bit` (re-emitted — it already carried the
`of T?` literal, its call-site `gap_arg` test only read a local's single
write — and keeps its baselined PASS).

The trap this turn paid for: the first version also added the LITERAL-argument
mark to `cr_scan_gap_params`'s marking loop. Marking a literal is harmless for
`gap_params` (the annotation) but it also put the local's name into
`gap_arrays` whenever a *later* binding inherited the mark, and `gap_arrays`
suppresses the `.tap` identity spelling for a self-returning iterator — the
n46/n47 canary `test_iter_bound_evaluated_once` regressed. A literal carries
its own `of T?`, so it is marked in the EMITTER only
(`cr_arg_is_gap_array_param`); the marking loop consults that same predicate,
which is both simpler and correct for a re-bound alias (`a = x` beside
`a = [..]`, where `cr_local_single_write_value` answers -1).

Verification: 128 gap/nil-family programs through the corpus harness → **128
PASS**, including both changed programs and the five gap canaries
(`user_eq_on_nil_slot`, `or_default_never_nil`, `nil_narrowing_flag_window`,
`iter_bound_evaluated_once`, `array_pad_through_sequence_receiver`).

## Still refused / unchanged (this rung's edges)

- `a[i] ||= v` growth, and any store the ivar model's length-simulation cannot
  spell (a computed index, `push`/`<<` growth inside a callee).
- A growing parameter whose reads escape through an ivar, a constant or a
  global, or whose scope holds a use outside the admissible set.
- A parameter whose callee keeps no provable past-the-end store (e.g.
  `h[k] = a.size`): the caller's literal keeps its type, so the store's own
  nil-extension stays the parked rung.
- The helper chain deeper than one hop, and a non-parameter receiver.
- The boxed-container model, the emitted-union member list, the
  class-value/virtual-dispatch rung, `Hash#flatten(-1)`, `Hash#update` with a
  block, `method(:m)` values, Complex and the step/enumerator VALUE model
  stay parked as BLOCKERS records them.
