# The keyword-rest parameter (`def f(**opts)`) as one positional hash

Date: 2026-12-03 (iteration 53, phase n238)

## Question

`keyword/rest parameters` was the largest bucket after n237 (45 sole-obstacle
programs, 362 first-obstacle). Crystal has no catch-all named parameter, so the
kwrest half (`def f(**opts)`) was refused at the def site and every call site
with keywords then refused as `a keyword-argument hash in a positional
position`. Can the def be emitted as one positional `Hash(Symbol, SpValue)` and
the call sites hand it the keyword hash?

## Hypothesis

At HEAD the analyzer already types the kwrest local `TY_SYM_POLY_HASH`, and
`cr_map_type` spells that `Hash(Symbol, SpValue)`. So the def site can simply
declare that positional parameter, and every read of `opts` in the body keeps
the emitter's existing boxed-hash path. Calls need only convert the trailing
`KeywordHashNode` to the same value.

## Probe (design validation before the emitter change)

`test/issue_3111.rb` (`def f(**k); p k; end` with four keyword calls and `f()`)
was hand-patched in `/tmp/exp/kwrest/probe.cr`: the runtime prelude of an
emitted program plus `def f(k : Hash(Symbol, SpValue))`, literal calls spelled
`f({ :value => sp_box(["x"]) })`, and the empty call `f(Hash(Symbol, SpValue).new)`.

- `sp_box(Array/Hash)` wraps in `SpBox`, whose `inspect` forwards to the
  container, and Crystal 1.21 renders a Symbol-keyed Hash as `{a: 1}` (Ruby
  4.0's own format). Output was byte-identical to CRuby for all five lines.
- Ruby 4.0.9 probes: `f(**{"a"=>1})` keeps the STRING key (`{"a" => 1}`), so a
  hash whose keys are not provably Symbols must stay refused; `{**h, a: 9}` is
  `h` merged with the literal later, `{a: 3, **h}` the literal merged with `h`
  later (last value wins, first position kept); `**nil` adds nothing; the
  missing-keyword check runs before any optional default is evaluated.

## Implementation

- **Def site** (`cr_emit_method`): a named `KeywordRestParameterNode` becomes
  `name : Hash(Symbol, SpValue) = Hash(Symbol, SpValue).new`. With declared
  keywords beside it the parameter is a temp (`__spkwN`) and a body prologue
  binds each declared keyword out of it: Ruby's `missing keyword(s)` list in
  declaration order first, then `sp_unbox_*` by the analyzer kind (a REQUIRED
  keyword whose analyzer type is unknown from a `**hash` call site stays the
  boxed `SpValue`, matching the poly path the body's reads use), then the
  kwrest local as `__spkw.reject { |k, _| k == :declared }`.
- **Call site** (`NK_KeywordHashNode` arm): when the callee scope has a named
  kwrest, the keyword hash is emitted as one `Hash(Symbol, SpValue)` value.
  Each literal pair is a fresh one-element literal (`{ :k => sp_box(v) }`), each
  `**h` is `sp_kw_hash(h)` (a gated copy/box helper), chunks are merged in call
  order, `**nil` contributes nothing, and a non-Symbol literal key or a `**`
  operand not provably a Symbol-keyed Hash is a named refusal.
- **Guard**: a kwrest callee skips the named-argument binding checks (its
  prologue owns the missing-keyword raise) but keeps the positional-count
  check, which is Ruby's `wrong number of arguments` text.

Two measured corrections:

1. A def with an OPTIONAL positional parameter before the kwrest cannot be
   reached: `def inner(event = nil, **filters)` + `inner(key_down: :escape)`
   emitted `inner({key_down: ...})`, which Crystal binds to `event` — CRuby
   printed `nil?=false keys=[]` where the reference says `nil?=true
   keys=[:key_down]`. A def with any optional positional parameter is now
   refused, which restored the honest refusal for both exposed programs.
2. A required keyword whose analyzer type is `TY_UNKNOWN` (the call passed
   `**h`, so the analyzer has no literal key type) has no `sp_unbox_*`; binding
   it as the boxed `SpValue` keeps the body on the emitter's poly path and
   made the canary `test/kwargs_double_splat_forward` byte-identical.

## Result

The 32 `**`-def programs whose only obstacles were this family and the
keyword-hash arm moved to 7 PASS / 0 DIFF / 0 BUILDFAIL; the whole 614-program
`**` surface then re-ran through the corpus harness:

```
REFUSED -> PASS  test_anon_double_splat_forward
REFUSED -> PASS  test_double_splat_kwargs
REFUSED -> PASS  test_exception_detailed_highlight_override
REFUSED -> PASS  test_issue_3111
REFUSED -> PASS  test_kwargs_double_splat_forward
REFUSED -> PASS  test_kwargs_splat_unknown_keyword
REFUSED -> PASS  test_kwsplat_literal
REFUSED -> PASS  test_user_to_hash_splat
```

(plus n237's three `**hash`-call gains, still PASS). 0 PASS regressions, 0 new
DIFF, 0 new BUILDFAIL. Manifest delta is exactly those eight programs.

## Residual frontier (measured at this HEAD)

`keyword/rest parameters` is 48 sole-obstacle; only 8 of them still declare
`**`, 40 are the plain `*rest` / post-parameter / optional-before-required
shapes. `a keyword-argument hash in a positional position` is 51 sole-obstacle
and heterogeneous (builtin keyword calls: `Float#round(half:)`,
`Time.new(in:)`, `IO.for_fd(autoclose:)`, `File.read(external_encoding:)`,
`String#gsub` with a Hash, `warn(category:)`, plus a few user calls).
