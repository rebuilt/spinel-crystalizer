# 2026-11-24 — the splice's return count was its sentinel (phase n85)

## Hypothesis

`cr_call_args_spliced()` reported failure by returning the ORIGINAL `argc` and
the caller tested `if (spliced_n != argc)` to decide whether the call had been
rewritten. A splat that splices to exactly one argument — `f(*[x])`,
`h.except(*ks)` with `ks = [:a]`, `Track.new(*[3])` — then looks like a refusal,
so the spliced list was thrown away and the SplatNode kept its named refusal.

Test: make the signal explicit (an `int *spliced` out-parameter set on every
success) and see whether the sole-`SplatNode` bucket moves.

## Experiment 1 — the count fix alone

```sh
make -j"$(nproc)" bin/spinel
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/string_splat_global_toplevel.rb -S   # was: SplatNode
bin/spinel --target crystal test/string_splat_global_toplevel.rb -S > s.cr
crystal build --release -o s.bin s.cr
ruby test/string_splat_global_toplevel.rb > ref.out; ./s.bin > got.out; diff -u ref.out got.out
```

Result: the program emits, builds, and prints `"g!"` — byte-identical to CRuby
(the global's value reaches the parameter as one positional argument; Ruby
wraps a one-element splat in an Array, the splice hands it over directly).
Manifest delta after the fix: exactly one program (`string_splat_global_toplevel`
REFUSED → emitted).

## Experiment 2 — why `hash_merge_except_splat` still refused

```sh
printf 'p({ a: 1 }.merge(*[{ b: 2 }]))\n' > k.rb     # inline literal  -> EMITTED
printf 'hs = [{ b: 2 }]\np({ a: 1 }.merge(*hs))\n' > l.rb  # via a local -> SplatNode
```

The inline form splices; the local-read-back form does not, so the refusal was
in the `indirect` purity rule, not in the arity. `cr_splat_elem_pure(..., lits=1)`
admits a container literal by walking its `elements` — but a **hash** literal's
`elements` are its ENTRIES (`AssocNode`s), and an entry kind is not in the pure
list, so every hash element was "impure" and the splat was refused.

Fix: test a hash literal as key-beside-value per entry, and refuse an entry with
no key/value (`{ **h }`). Same command after the fix: `l.rb` emits
`p({ :a => 1_i64 }.merge({ :b => 2_i64 }))`, and
`test/hash_merge_except_splat.rb` builds and prints

```
{a: 1, b: 2}
{b: 2}
{a: 1, b: 2}
{b: 2}
```

byte-identical to CRuby.

## Verification

- `bash scripts/crystal_emission_manifest.sh generate` → delta is exactly those
  two programs (both previously REFUSED, now emitted): 2,382 emitted / 9,159.
- `bash scripts/crystal_agent_gate.sh` → **green** (ledger agree=132, diverge=0).
- `bash scripts/crystal_corpus.sh` over the two-program manifest delta → both
  **PASS**.

## Conclusion

Both pieces are one rung: the call-argument splat splice now survives a
one-element list and now sees a hash literal as a pure element. 2 REFUSED→PASS,
0 regressions, 0 new DIFF.

## What is left of the bucket (12 programs, first obstacle after this rung)

| program | line | why it still refuses |
|---|---|---|
| `class_value_yielding_cmethod_splat` | 12 | `klass.pick(*args)` — the callee is a CLASS VALUE; no scope to consult |
| `cls_fact_splat_arguments` | 11 | `a.concat(*l)` — the read-back elements are `B.new(...)` (impure; n82's rule) |
| `issue_3208` | 4 | `words.push(*values.map { _1 })` — runtime-length splat |
| `inline_yield_splat_operand_inline` | 8 | `blk(*pairs(3) {…}) {…}` — a block beside the splat, and a yield callee |
| `instance_exec_direct_splat` | 20 | `b.instance_exec(*args) {…}` — block beside the splat |
| `recv_method_splat` | 20 | `o.opt(*[1])` — DEFAULT parameters: the user-arity rule refuses |
| `splat_slice_keys` | — | the analyzer's fixed-arity expansion of `slice` (analyzer change, blocked) |
| `case_when_splat_boxed_subject` | 12 | `when *ROLES` over a boxed subject |
| `case_splat_when_case_eq` | 14 | `when *klasses` — the parked class-value model |
| `boxed_file_printf` | 16 | `f.printf(fmt, *a)` — runtime-length splat |
| `file_join_splat_unknown_length` | 7 | `File.join(*parts)` — no callee scope, runtime length |
| `boxed_reader_named_like_time_method` | 11 | `Track.new(*[3])` — `new` is not in the variadic list and has no callee scope |

The cheapest next slice of that list is `Track.new(*[3])`: a statically-known
splat whose callee is a class constructor, gated on the class's `initialize`
having a plain positional list (n82 reverted an UNGATED static-arity route
because a constructor whose `initialize` has rest/kwrest parameters binds the
elements differently — `test/constructor_param_names_with_splat_args`).
