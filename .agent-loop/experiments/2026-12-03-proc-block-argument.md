# n235 — the `each_index` index as Ruby's Integer (the `&pr` block argument)

Date: 2026-12-03. Item: the `proc` local used as a BLOCK ARGUMENT (`&pr`),
handed off as the largest first-obstacle bucket (`method 'proc' is not in the
Crystal subset`, 111 programs / 28 sole-obstacle over run `20261203-123245`).

## Measurement 1: the pin's premise was stale

`test/each_index_forwarded_proc.rb` refuses at line 10 (`pr = proc { ... }`),
so the first reading was that `cr_proc_local_uses_ok` rejects the `&pr` use.
It does not: the analyzer's **forwarded-callable desugar**
(`desugar_value_callable_forwards`, `src/analyze_desugar.c`) already rewrites
`recv.m(&callable)` at every method `ty_block_yield` knows into a real block
`{ |__fwd_N_0| pr.call(__fwd_N_0) }`. Measured directly:

```sh
ruby -e 'x=[1,2,3]; pr=proc{|i| i*2}; p x.map(&pr)' > d.rb
bin/spinel --target crystal d.rb -S     # unsupported=0, emits
# emitted: p((x.map() do |__fwd_20_0| pr.call(__fwd_20_0) end))
```

So `map(&pr)`, `each(&pr)`, `select(&pr)` and friends already translate. The
refusal at the `proc` literal is the pin's second reading of the same call:
`cr_proc_lowered_call_ok` declines the lowered block for a named list of
methods, and `each_index` was on it because Crystal's `each_index` yields an
**Int32** index while Ruby's (and the analyzer's block parameter type) is an
Integer / Int64. The desugared `pr.call(__fwd_0)` therefore handed an Int32 to
a `Proc(Int64, Nil)` and did not type-check.

Cheap probe of the two halves:

```sh
pr = ->(i : Int64) { print i }
[1,2,3].each_index(&pr)     # Crystal: no overload matches Proc(Int64, Nil)#call with type Int32
```

## Change

Two pieces, both mechanical:

1. `cr_emit_block` binds a one-parameter `each_index` block through the same
   Int64 conversion the two-value `each_with_index`/`with_index` form already
   uses (`__spixN.to_i64`), so the analyzer's Int64 parameter type is the
   Crystal type in the body. This applies to a literal `{ |i| }` block too —
   Ruby's index is an Integer everywhere — and it is exactly what
   `array_new_idx` does one line above for `Array.new(n) { |i| }`.
2. `cr_proc_lowered_call_ok` no longer refuses `each_index` (the measured
   reason is gone); `gsub`/`sub` with a replacement argument keep their
   refusal.

## Result

`test/each_index_forwarded_proc` REFUSED → **PASS**, byte-identical to CRuby:

```
0 1
0 10 20
0 10 [4, 5]
01["a", "b"]
```

Emission manifest delta is 5 programs: the target (now emitted) plus the four
baselined PASSes that emit an `each_index` block
(`test_block_param_sibling_collision`, `test_container_loop_root`,
`test_issue_2930`, `test_issue_3157`), all re-run and unchanged. A 30-program
`each_index` subset moves exactly the target row (0 PASS regressions, 0 new
DIFF). Full gate green (`agree=177 refuse=18 diverge=0`).

## What the rest of the 111-program bucket still needs (measured)

Re-emitting all 111 programs with the new binary moves four of them out of the
`proc` refusal, and only the target changes status:

- `test_lambda_strict_arity` → "a lambda/proc (`-> {}` / `lambda` / `proc`)"
- `test_scan_subject_case_when_param_proc` → "proc/lambda parameters (only a
  plain required-parameter list is translatable)"
- `test_super_unrelated_proc_result` → "a `super` with a block argument"
- `test_each_index_forwarded_proc` → PASS

So the bucket is not one rung: its 111 first-obstacle programs name the `proc`
call for many different reasons (a Proc value stored in an ivar/global/array,
rest/post parameters, a `return`/`break` inside the body, a String handle).

`test/array_eq_cross_kind.rb` (the handoff's second test) is the **rest/post
parameter** shape, not a `&` use: `proc do |*a, b|` → `cr_proc_params` returns
-1 for a prologue/post list, so the literal is never spelled. A `|*a, b|` Proc
needs (a) a variadic Crystal spelling and (b) Ruby's split of the arguments
between the rest and the post parameter, and the program then compares the
rebuilt arrays; it is a separate rung from the block argument.
