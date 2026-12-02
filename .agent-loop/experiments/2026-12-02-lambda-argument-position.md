# 2026-12-02 — a lambda literal in ARGUMENT position: measured, 0 gains, parked

Item: the 2026-12-02 handoff's NEXT item — claim a `->(x) { … }` handed as a CALL
ARGUMENT when the analyzer types the callee's parameter `TY_PROC` and every read
of that parameter is a `.call` at the literal's arity.

## Hypothesis

A literal handed to a method parameter that the analyzer types `TY_PROC` is the
same object model as the existing local-bound pin: the callee is its only holder
and the `.call` sites are the only places its parameters are bound. Claiming it
should turn a slice of the 80 sole-obstacle `lambda/proc` programs into PASS.

## Probes (before the change)

```
def f(g) = g.call(2)      # REFUSED: a lambda/proc
p f(->(x) { x * 2 })      #   -> after the pin: emits, builds, prints 4

def apply(fn, v) = fn.call(v)
p apply(->(x) { x + 1 }, 41)   # emits, builds, prints 42
```

Both are argument-position shapes, so the pin is implementable. It was
implemented as:

- `cr_proc_param_uses_ok` — the parameter twin of `cr_proc_local_uses_ok`;
- a scan arm in `cr_scan_proc_literals` for a literal whose parent is an
  `ArgumentsNode`, gated on `cr_arg_param_var(...)->type == TY_PROC`;
- an argument-position arm in `cr_proc_param_spell` that collects the literal's
  parameter types from the callee parameter's `.call` arguments (the analyzer
  leaves the literal's own parameter POLY in this shape).

The emitter built and both probes were byte-identical to CRuby.

## Corpus measurement (the discriminator)

```
JOBS=16 bash scripts/crystal_emission_manifest.sh check
  -> NEW-EMIT  test_string_yield_captured_param
```

Exactly ONE program in the whole corpus changed emission, and it moved
**REFUSED → BUILDFAIL**:

```
struct …/y.rb emission:
  y(s) do |q|
    ->(__cap_5_q : String) {
      f = ->() { __cap_5_q.<<("!") }
      f.call()
    }.call(q)
  end
crystal build: Error: undefined method '<<' for String  (__cap_5_q)
```

The claimed node is the ANALYZER-SYNTHESIZED lambda for the block
`y(s) { |q| f = -> { q << "!" }; f.call }` (a `__cap_N_` capture parameter), not
a source-written argument. That is the parked mutable-String-capture model: the
capture parameter is typed `String` and the body appends in place.

The other argument-position candidates stay refused for reasons the pin cannot
reach without a bigger rung, measured over the 80 sole-obstacle bucket:

- `test/poly_user_two_arg_aref.rb` — the callee parameter is POLY (other call
  sites pass a Grid/Array/String) and the invocation is `object[1, 2]`
  (Proc#[]), not `.call`;
- `test/nested_proc_arg_channel.rb` — the callee RETURNS the proc
  (`mapping(->(n) { n * 3 }).call(conj)`), so the value ESCAPES; the
  parameter's reads are not `.call` sites and the literal's own parameters are
  never bound by the callee at all;
- `test/curry_*`, `test/issue_2874`, `test/issue_3117` — the literal reaches
  `Proc#>>`/`#<<`/`&(…)`/`reduce`, the parked Proc VALUE model;
- `test/hash_default_proc_*` — `Hash.new { }` / `default_proc=`, a builtin
  parameter, not a program method;
- `test/poly_call_keywords_beside_class_call.rb` — the literal has a keyword
  parameter, which `cr_proc_params` refuses.

`poly_call_user_call_arity_shadow.rb` (`Seam.add(->…)`) resolves no callee at
all (`cr_arg_param_var` -> NULL; the module's method is defined indirectly), and
`captured_regexp_cell_scan.rb` pushes the literal into a container
(`matchers.push(->…)`), the Proc-value model again.

## Conclusion

0 PASS gained, 1 REFUSED→BUILDFAIL exposure over the whole corpus, so the change
was reverted and the slice is parked (BLOCKERS.md). A future attempt must:

1. exclude analyzer-synthesized block lambdas (`__cap_N_` capture parameters and
   any literal whose block came from a `BlockNode` desugar), or land the
   mutable-String capture model first;
2. treat the escaping-return shape (`def m(f) = f` then `m(->…).call`) as its
   own case — it needs the Proc value model, not this pin;
3. accept `Proc#[]` as a call alias in the callee body if a corpus program is
   found where that is the only gap.

No source change landed. HEAD stays at PASS 2,461 / DIFF 34 / BUILDFAIL 115 /
REFUSED 6,547 (n190).
