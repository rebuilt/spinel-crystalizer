# 2026-11-24 — proc-literal parameters take the `.call`-site type union

## Item

`## NEXT` asked for the next slice of the `-> { }` / `lambda` / `proc` bucket.
The gate census (below) named `polyparam` as the dominant obstacle by far, so
the item was: give a proc-literal parameter the type its call sites hand it,
instead of refusing whenever the analyzer's own type for the parameter is
unknown.

## Hypothesis

`cr_proc_param_ty` returns TY_UNKNOWN for `->(x) { ... }`'s parameter (the
analyzer never types it), and `cr_proc_params` then refused unless every
literal call argument pinned one type. `cr_proc_local_uses_ok` already restricts
the proc *local* to `.call` receivers, so the emitter can enumerate every value
the parameter ever receives: the argument types of the `.call` sites. A union of
those types is exactly what Ruby lets the body see.

## Gate census over the bucket (instrumented build, 118 programs)

Programs in the bucket (118), counted per gate they hit at least once (a program
can appear in several rows):

| gate | programs |
|---|---|
| `polyparam` (parameter type unknown / not pinned) | 53 |
| `jump` (`break`/`return`/`next` in the body) | 24 |
| `nobinding` (numbered or destructured parameters) | 23 |
| `paramshape` (optional/rest parameters, defaults) | 15 |
| `use_escape` (the proc value used beyond `.call`) | 14 |
| `PINNED` (already claimed) | 11 |
| `use_arity` (`#arity`, `#curry`, `#parameters`) | 5 |
| `mutates` (body writes an outer variable) | 4 |
| `use_rebind` (`instance_eval`-style rebinding) | 3 |
| `lit` (no `.call` site at all) | 2 |
| `use_recurs` (the literal calls itself) | 1 |

(The gate counts came from a temporary `fprintf` in the pre-pass, since
reverted; the raw per-node lines were not kept. `.agent-loop/experiments/raw-proc-whys.txt`
is the reproducible version of the same census, taken with the shipped binary:
one row per bucket program, `<program>` then EVERY refusal reason
(`SPINEL_CRYSTAL_WHYS=1`), joined with `|`. A row whose reasons are only the two
proc reasons — `method 'proc' is not in the Crystal subset` and `a lambda/proc
(-> {} / lambda / proc)` — names a program whose sole blocker is the proc gate;
`scripts/crystal_obstacle_survey.sh` gives the loop-wide histogram of the same.)

## Experiment

```sh
make -j"$(nproc)" bin/spinel
bash scripts/crystal_emission_manifest.sh generate
git diff test/crystal_emission_manifest.txt      # 2 rows: empty hash -> real hash
printf 'test/lambda_param_written_int.rb\ntest/proc_poly_value_return.rb\n' > /tmp/two.txt
bash scripts/crystal_corpus.sh /tmp/two.txt /tmp/two 2
```

Manifest delta is EXACTLY two programs, and both were refused at HEAD:

```
-       test_lambda_param_written_int      ->  cb141147398a…
-       test_proc_poly_value_return        ->  35f57330f838…
```

Both go REFUSED→PASS, byte-identical to CRuby:

```
PASS        test_lambda_param_written_int
PASS        test_proc_poly_value_return
```

HEAD refused them with

```
spinel: test/proc_poly_value_return.rb:5: method 'proc' is not in the Crystal subset (4 total outside the subset)
spinel: test/lambda_param_written_int.rb:9: a lambda/proc (`-> {}` / `lambda` / `proc`) (2 total outside the subset)
```

The emission that replaces the refusal spells the parameter as the union the
call sites hand it, one spelling per parameter, deduplicated and ordered by
first appearance:

```crystal
pair = ->(a__bp74 : (String | Int64), b__bp74 : (String | Int64)) { "#{a__bp74}=#{b__bp74}" }
mk   = ->(a__bp104 : Int64, b__bp104 : String) { [a__bp104, b__bp104] }
```

(`mk` keeps two concrete parameters: its one call site is literal, so the pin
still answers.) The written-parameter case takes the same union, which is what
Ruby's binding does too — `q` in `->(q) { q = 5; p q }` called with `Pt.new(1)`
is `Pt | Int64`.

## Tightening measured with the widening

`cr_proc_arg_hands_handle` refuses a `.call` argument that hands the *mutable
String handle* (`+"s"`, a `String#dup`, a read of a mutable-String local/ivar),
because the parameter's `String` arm would copy it while the callee's `SpStr`
arm keeps the shared handle — a divergence the mutable-String model has to
close, not the parameter spelling.

That gate is load-bearing, measured with an env-guarded switch on it
(`SPINEL_NO_HG=1`, then reverted):

| | emit | refused |
|---|---|---|
| handle gate on | 1 of the 118 (`test_proc_poly_value_return`) | 117 |
| handle gate off | 3 | 115 |

The two extra emits are `test_poly_receiver_cmethod_arity_unbound` and
`test_string_handle_nil_local_tap`, and BOTH fail to build — `s.<<("!")` /
`x.<<("!")`, `String#<<` on an immutable String, the parked mutation model:

```
poly_receiver_cmethod_arity_unbound: BUILDFAIL  1964 | s.<<("!")
string_handle_nil_local_tap:         BUILDFAIL  1907 | x.<<("!")
```

So the gate converts two would-be BUILDFAILs into named refusals today, and its
handle-divergence argument is why the arm stays out even once the mutation model
lands. (`test_lambda_param_written_int` is not in the 118 list — its HEAD
refusal is the `-> {}` / `lambda` / `proc` message, not `method 'proc'` — so the
corpus-wide emit set is those two programs and nothing else.)

The full-corpus manifest delta confirms nothing else moved.

## Also in this commit (measured corpus-neutral)

The same run carries two nil-extension/gap-model pieces that the manifest delta
proves corpus-neutral (no third program changes hash):

* `cr_callee_param_takes_nil_array` now accepts reads from the parameter's
  *declaring class* scope, because Crystal binds a block to the scope where the
  method is declared — a read in an included module's `each` body is not in the
  parameter's scope. (An earlier version enumerated `g->c->methods[]`, which is
  a `CrGen` field, not a `Compiler` one; `Scope.class_id` gives the same fact
  directly.)
* `cr_register_local_alias` records a block-local bound to a splat parameter
  (`g = e` inside the block that receives the pair), and `cr_recv_gap_array`
  treats that alias like the parameter itself.

## Conclusion — landed

`polyparam` is NOT a 53-program rung: the widening buys 2 PASS. 18 of the 53
`polyparam` rows also hit another proc gate (`nobinding` 6+1, `paramshape` 3+1,
`use_escape` 2, `PINNED` 5, `use_arity` 1, `mutates` 1), and the remaining 35 are
`polyparam`-only per the instrument — yet they STILL refuse with the widening
landed, each on a second obstacle the proc-family instrument cannot see
(`SPINEL_CRYSTAL_WHYS=1`): `block_arg_eval_order` a `&b` block parameter,
`celled_op_assign_types` `method 'Complex'`,
`frozen_hash_refuses_shift_compact_default` / `force_encoding_arg_first`
`method 'freeze' is not available`, `forwarded_proc_to_poly_iterator` a second
`proc` site behind the first, `fallback_block_argument` a compiler-synthesized
helper, and the `curry_*` trio `Proc#curry` itself. That is the measured precedent
the handoff named, once more: the shape of the bucket, not its size, decides.

The next slice of this bucket is therefore `nobinding` (23): a numbered parameter
(`-> { _1 + 1 }`) is a synthesised parameter list the emitter can rename and
rewrite, and `proc { |(a, b)| }` is the pair/auto-splat model it already has. The
`&local` block-pass (`use_escape`) and the non-local `return` (`jump`) are parked
in `BLOCKERS.md` with their unblocks.
