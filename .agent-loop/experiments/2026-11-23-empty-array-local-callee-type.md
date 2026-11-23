# 2026-11-23 — phase n56: an empty-literal LOCAL takes the callee's concrete parameter type

## Item

n55's named next seam, the last member of its three-program cluster
(`experiments/2026-11-23-boxed-array-arg-locals.md`):

```
test/empty_array_param.rb   Error: expected argument #1 to 'collect_names' to be
                                    Array(String), not Array(SpValue)
                            Overloads are: - collect_names(buf : Array(String))
```

The program: `names = []` beside `collect_names(names)` with
`def collect_names(buf); buf.push("alpha"); buf.push("beta"); end`. The callee's
own pushes type its parameter `Array(String)`, so the parameter is ANNOTATED
`Array(String)`; the local has no push of its own, so the declaration fell
through every element-evidence arm to the boxed carrier and Crystal refused the
call.

## Hypothesis

Iteration 580's rule for a DIRECT literal argument — "an empty array literal
takes the callee's own parameter type" (`cr_arg_param_type`, used in the
`NK_ArrayNode` empty-literal arm) — carries through the local: the local and the
parameter are the same Ruby object, so their spellings must agree. When the
local's every argument site names a parameter the emitter annotates with ONE
concrete element type, the declaration emits that array.

## Probe

`bin/spinel --target crystal test/empty_array_param.rb -S`, then
`crystal build --release`. The first error is the one above; the emitted program
shows `names = Array(SpValue).new` (the unannotated fall-through — no pin
claimed it, so the `poly_arrays` declaration arm never ran) beside
`names1 : Array(String) = [] of String` (whose own `push("more")` decided it)
and `result_pf = push_floats(Array(Float64).new)` (iteration 580's rule, working
for a direct literal).

## Landed

`cr_local_callee_array_elem(g, name, use, out)` — walks every read of the local
in its scope and asks `cr_arg_param_var` (the one resolver every "what does the
callee's signature say about this argument" question already uses):

- a read that is not an argument of a resolvable user call (`puts names`,
  `names.size`) is not evidence and is ignored;
- a read inside a `SplatNode` answers 0 — the splat hands out elements, not the
  array, and the boxed spelling may be what makes that call work;
- a parameter that is not a concrete array, or that some other annotation
  outranks (`poly_array_params`, `spstr_array_params`, the gap model), answers 0;
- two sites that disagree answer 0, so the pin keeps winning;
- `cr_local_binds_empty_array` gates the whole thing: only a local written by an
  empty literal asks this question.

The declaration arm sits at the END of the empty-literal chain in the local-write
path — after the refuse, the widen, and the pushed-element arms, and gated off
the `gap_arrays` / `self_hold_arrays` / `callee_box_arrays` pins, which all own
other spellings of the same binding. `test_empty_array_param` is the only
program in the corpus whose declaration reaches it.

## Measurement

- `crystal_emission_manifest.sh check`: **exactly one CHANGED row** —
  `test_empty_array_param`. Nothing else in the corpus emits the shape, so the
  change cannot move any other program's verdict.
- That program: BUILDFAIL → **PASS**, byte-identical to CRuby (all 15 lines:
  `1.5 2.5 alpha beta 2 4 go go! stop stop! hi more hi again 42 7 base2 more`).
- 14-program subset (the target, n55's two targets, the pin/widening canaries and
  the gap/pin canaries): **12 PASS / 1 BUILDFAIL / 1 REFUSED** — the only
  transition is the target. `test_ptr_array_push_poly_value` keeps its recorded
  BUILDFAIL at its next seam, and `test_nil_extension_gap_store_object`, named in
  n55's note, is not a file in this tree; the corpus harness scores a missing file
  as REFUSED. The two possibly-owed inventory rows
  (`test_hoisted_store_clears_nil_bit`, `test_array_nil_bit_after_shift_and_backtrack`)
  both measure PASS, so the inventory owes nothing.
- `crystal_agent_gate.sh`: **green** (`agree=131 refuse=17 diverge=0`, inventory
  clean at 30 rows).

So HEAD is the measured `20261123-031454` (2,203) plus phases n50–n56: **8 PASS
gains** not yet in the ledger, the last two of them n55's.

## Note for the follow-up

The same rule exists for a HASH (`cr_arg_param_hash_ty`) and for a direct
literal (`cr_arg_param_type`); this is the array-through-the-local twin. The
multi-assign fast path (`cr_emit_empty_array_local`) still asks only the push
scan — unmeasured, so untouched.
