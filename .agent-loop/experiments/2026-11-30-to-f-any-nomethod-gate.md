# n153 — declare `NoMethodError` when only the `sp_to_f_any` catch-all needs it

## Hypothesis
The `NoMethodError` class-declaration gate in `codegen_program_crystal` lists
`uses_to_i_any` but not `uses_to_f_any`.  The `sp_to_f_any` helper block
(emitted under `uses_int_conv || uses_float_conv || uses_to_i_base ||
uses_to_f_any || uses_to_i_any || ...`) ends in
`raise NoMethodError.new(...)`, so a program whose ONLY NoMethodError producer
is that catch-all (a boxed/SpValue `to_f` receiver) references an undefined
constant and build-fails.

## Exact change (src/codegen_crystal.c, ~line 59395)
old:
```
  if (g.uses_step || g.uses_step_iter || g.uses_to_i_any || g.uses_case_op ||
      g.uses_len_any || g.uses_sum_any || g.uses_no_method_error ||
```
new:
```
  if (g.uses_step || g.uses_step_iter || g.uses_to_i_any || g.uses_to_f_any ||
      g.uses_case_op || g.uses_len_any || g.uses_sum_any ||
      g.uses_no_method_error ||
```

## Measurement
- Manifest delta is the blast radius; every moved program is re-run through
  `scripts/crystal_corpus.sh`.
- Gate: `scripts/crystal_agent_gate.sh`.

## Result

Manifest delta is exactly THREE programs (the authoritative blast radius), all
re-run through `crystal_corpus.sh`:

| program | before (baseline) | after |
|---|---|---|
| `test_shared_string_read_back_conversions` | PASS | PASS |
| `test_time_to_f_nanosecond_count` | PASS | PASS |
| `test_toplevel_include_copied_method_nil_arg` | REFUSED (stale run) | BUILDFAIL at `expected argument #1 to 'f' to be Int64, not Nil` |

Both PASSes still build and print byte-identically (hand-checked the first from
a hand-built `.cr`). The BUILDFAIL is NOT caused by this change: its `to_f`
call is a `(Int64 | Float64 | Nil)` union whose members all have typed arms, so
the catch-all is never instantiated; the added declarations are dead text, and
the failure is the pre-existing include-monomorphization seam.

**Key measurement: Crystal resolves a constant inside a generic def only when
one of its overloads is INSTANTIATED.** So the gap is invisible for every
program that only calls the typed `sp_to_f_any` arms — which is why no corpus
program moved. The bug is real and reproducible only when a user object reaches
the catch-all:

```ruby
class Foo; end
[Foo.new, 2.0].each { |x| p x.to_f }
```

PRE-change: `crystal build` → `Error: undefined constant NoMethodError`
(probe2.cr:2145). POST-change: builds, and the raised
`NoMethodError: undefined method 'to_f' for an instance of Foo` matches CRuby's
class and message. A rescued variant (`e.class.to_s`, `e.message`) is
byte-identical, and is now the ledger case
`to_f_catch_all_declares_nomethoderror`.

Gate: `scripts/crystal_agent_gate.sh` → `GATE: green`,
`agree=149 refuse=16 diverge=0`, build/refusal/manifest/inventory all ok.
No corpus status move; the count at HEAD stays
PASS 2,364 / DIFF 34 / BUILDFAIL 97 / REFUSED 6,662.
