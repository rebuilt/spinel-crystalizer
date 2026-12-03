# A proc value passed to a method that only calls it (phase n216)

Date: 2026-12-03 (iteration 30)

## Item

The proc bucket's remaining bounded group: `f5(double)` — a pinned proc
literal/local handed to a user method whose body calls the parameter
(`def f1(g) = g.call(1)`). At HEAD the whole program kept the lambda/proc
refusal. Survey (porting `2026-12-02-proc-inline-call.md`'s bucket): of the 803
refused programs that mention `lambda`/`proc`/`Proc.new` in run
`20261202-220956`, a heuristic scan for "a proc-bound local or inline literal
passed as an argument to a `def` whose parameter is only `param.call`ed" names
`test/lambda_inference_chain.rb`, `test/proc_called_from_two_scopes.rb`,
`test/proc_escaped_arg_types.rb` and (via `inside(h, f) = h.transform_values(&f)`,
which the analyzer lowers into `f.call(...)`) `test/transform_values_block_argument.rb`.

## Hypothesis and first probe

Crystal's UNANNOTATED top-level parameter is monomorphic per call site, so the
Proc value itself never has to exist:

```crystal
def f1(g); g.call(1_i64); end
def f2(g); f1(g); end
double = ->(x : Int64) { x * 2 }
puts f1(double); puts f2(double)
```

builds and prints `2`/`2` (`/tmp/exp/n216/w1.cr`). A union parameter from
disagreeing direct `.call` sites also works:

```crystal
sink = ->(x : (Array(Int64) | Array(Array(Int64)) | String)) { x.size }
```

prints CRuby's `3 / 2 / 4 ……` (`/tmp/exp/n216/w2.cr`).

So the rung is a GATE, plus a spelling source: the proc literal's parameters
have no direct `.call` site of their own — their types come from the callee's
terminal `.call` arguments, resolved through the call site that entered the
callee.

## Measurements that shaped it

* `cr_proc_local_uses_ok` refused the argument read at
  `if (p < 0 || nt_kind(nt, p) != NK_CallNode) return 0;` (an argument's parent
  is an `ArgumentsNode`, the call is its parent).
* The analyzer types `double`'s `x` POLY (`--emit-types`), and its
  `infer_lambda_param_types` chain leaves the same untyped, so
  `cr_proc_param_spell` had nothing to read: the type must be gathered from the
  terminal `.call`.
* `test/proc_escaped_arg_types.rb`'s `call1(pr, x) = pr.call(x)` passes its
  SECOND parameter: the terminal argument's type is the union of what the
  ORIGINATING call passed at that position (`0.25` / `3` / `"hi"` …), not the
  callee parameter's collapsed POLY — hence the entry-call substitution
  (`stack[depth]`, `cr_pproc_actual_type`).
* `test/proc_called_from_two_scopes.rb`'s `feed(s)` calls `s.call(rows)` where
  `rows = [[1],[2],[3]]` is typed TY_POLY_ARRAY, which `cr_map_type`
  deliberately does not map. The literal's own value is
  `Array(Array(Int64))` and nothing mutates `rows`, so that is spelled from the
  element kinds (gated on a single literal write and no mutating call).
* Reading the literal node as `parent[blk]` is right for the `proc { }` call form
  (blk is the block) but wrong for a `->` (blk IS the literal). Fixing it for
  every path turned the capture-lifted
  `->(__cap_5_q : String) { … }.call(q)` shape of
  `test_string_yield_captured_param` from a refusal into a BUILDFAIL
  (`undefined method '<<' for String`), so the literal node is computed for the
  ARGUMENT arm alone and the `.call`/`when` paths keep the old value.

## Result

Gate (`cr_pproc_walk`): unique top-level `def`, only required positional
parameters, called with exactly them; the parameter is only a `.call` receiver
at the literal's exact arity or forwarded as the same argument of another such
method; EVERY call site of every method in the chain hands a proc literal or a
local bound to one (`cr_pproc_sites_procish`, so a non-Proc instantiation can
never reach `p.call`).

Manifest delta is exactly four programs, all REFUSED→PASS byte-identically:
`test_lambda_inference_chain`, `test_proc_called_from_two_scopes`,
`test_proc_escaped_arg_types`, `test_transform_values_block_argument`. The four
re-ran through `scripts/crystal_corpus.sh` as 4 PASS, and the 65 baselined PASS
programs that mention `proc`/`lambda` re-ran as 65 PASS. Gate green (inventory
34 rows, 0 fixable; ledger agree=177 refuse=18 diverge=0).

`test/proc_arg_channel_released.rb`, the third member of the surveyed group, is
still REFUSED on `GC.stat` (the Crystal backend has no `GC.stat`), so it stays
an honest named refusal.

Counts at HEAD: **2,518 PASS / DIFF 34 / EXITDIFF 2 / BUILDFAIL 116 / REFUSED
6,489** (2,670 emitted of 9,159).
