# 2026-12-02 — Symbol#to_proc as a value (introspection fold)

Item: iteration 21, `Symbol#to_proc` on a literal symbol (`test/issue_3097.rb`).

## Hypothesis

`test/issue_3097.rb` is REFUSED at line 6 (`:upcase.to_proc.arity`) with
`method 'lambda' is not in the Crystal subset`. The analysis:

* the analyzer already lowers `:sym.to_proc` to a synthesized
  `lambda { |x, *r| x.send(sym, *r) }` node marked `stp_arity`
  (`desugar_enum_chain_shapes`, analyze.c:9538; and the poly-symbol block path
  at analyze.c:11147);
* the direct `:sym.to_proc.call(a, ...)` chain is already rewritten to
  `a.sym(...)` by `desugar_sym_to_proc_call_at` (analyze.c:10516), and that
  rewrite follows a local whose single write is a literal Symbol
  (`sym_static_value`, analyze_util.c:1213);
* only the introspection reads (`arity`, `lambda?`, `parameters`) leave the
  synthesized lambda in value position, where the emitter refuses the name
  `lambda`.

So the missing piece is a static fold of the introspection reads.

## Measurements

CRuby 4.0.9 (`ruby -v` = 4.0.9, revision 3e93b23afc):

```
$ ruby -e 'p :upcase.to_proc.arity; p :+.to_proc.arity; p :pow.to_proc.arity;
           p :sub.to_proc.arity; p :upcase.to_proc.lambda?;
           p :upcase.to_proc.parameters'
-2
-2
-2
-2
true
[[:req], [:rest]]
```

Every Symbol#to_proc is a lambda of arity -2 whatever the underlying method
takes (`:pow` is 2-ary, `:+` is 2-ary through the fixnum table, `:upcase` is
1-ary), which is exactly the `stp_arity` marker's reason for existing
(#3053).

Shape coverage before the change (`bin/spinel --target crystal -S`):

* `sed '6d' test/issue_3097.rb` emits and its built binary is byte-identical to
  CRuby — lines 1–5 and 7 already work, so the `.call` half of the item is
  already implemented in the analyzer;
* a bare `p :upcase.to_proc.arity` refuses at `lambda`;
* the same for `s = :upcase; p s.to_proc.arity` (the analyzer's `to_proc`
  rewrite also follows a literal-Symbol local), `p :upcase.to_proc.lambda?`,
  and the same through a local;
* `p :sub.to_proc.call("hello", *["l", "L"])` refuses at `SplatNode` — a
  splat `.call` site is not desugared (the desugar bails on a splat) and the
  splat argument node itself is unsupported. Every corpus occurrence of a
  splatted `to_proc.call` is on a **Method object**
  (`method(:m).to_proc.call(*args)` in `method_rebound_local_layout`,
  `method_to_proc_spread_past_16`, `poly_call_fast_abi_gate`,
  `poly_method_return_kinds`, `proc_call_wide_args`), which is a different
  model (Method), so the splat arm buys no corpus PASS and was not shipped.

Guard measurements:

* `class Proc; def arity; 99; end; end; p :upcase.to_proc.arity` answers 99 in
  CRuby. The analyzer rewrites the `class Proc` declaration's constant path,
  so both the class table and the AST show only `Object`
  (`symfold: class[0] name=Object ruby=Object`), which is why iteration 20's
  `n206` class-table guard was dead code (measured: the same shape with
  `pr = proc { |a| a }; p pr.arity` emitted `p(1_i64)`). The scope table does
  keep the method name, so the guard asks `cr_any_method_named` by NAME.
* `class Symbol; def to_proc; …; end; end` likewise decides the answer; the
  guard asks `cr_any_method_named(g, "to_proc")`.

## Change

* `cr_sym_to_proc_target` — the `stp_arity` lambda a read's receiver names,
  through a single-write local alias chain.
* `cr_emit_proc_intro_call` folds `arity` -> `(-2_i64)`, `lambda?` -> `true`
  for that target (a bare `parameters` stays refused; the `parameters.inspect`
  pair has no Crystal spelling).
* `cr_scan_proc_intro` (n206) now guards on the same scope-table names
  (`arity`, `lambda?`, `parameters`) instead of the dead class-table check.

## Results

Manifest delta (`crystal_emission_manifest.sh check`) is exactly:

```
NEW-EMIT  test_issue_3053
NEW-EMIT  test_issue_3097
```

Both are byte-identical to CRuby in a targeted run (`crystal_corpus.sh` over
the 82 programs that mention `to_proc`: PASS 5 / REFUSED 77 before and after,
with the two targets the only transitions; every previously PASSing program in
that subset holds).

`test/issue_3053.rb` is the arity/lambda? sibling and comes along with the same
fold; `test/issue_3097.rb` is the item's target. Two PASS for one small fold.

Residual (recorded, not shipped): the splat `.call` shape above, and a bare
`parameters` read (Crystal's `[{:opt, :a}]` rendering is not Ruby's
`[[:opt, :a]]`).
