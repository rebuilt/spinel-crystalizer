# Positional `const_defined?` over top-level constants (iteration 751,
2026-11-05)

## Item

`test_const_defined_deferred_early` (the next seam after iteration 749's
`const_get`).

## Measurement

```ruby
def Object.present(name) = const_defined?(name)
p Object.present(:A)   # false: A is not defined yet
A = 1
p Object.present(:A)   # true
```

The name is computed (a parameter), and Ruby answers from the constants
defined AT THAT POINT — but Crystal constants are compile-time, so a static
table cannot express the false/true pair. The receiver is the builtin Object.

## Change

A gated runtime flag table for TOP-LEVEL literal constants: `SpConstDef` (Crystal
does not support `$globals`, so class variables plus `get_/set_` accessors),
initialised false in the prelude and set true by the constant's own statement in
Pass 2. `sp_const_defined(n : Symbol)` answers from the flags (NameError-style
false otherwise). The fold fires only when (a) every literal-named program
constant is top-level (`cr_consts_all_top_level`), (b) the call is bare/self, or
on a receiver constant named `Object`, and (c) the enclosing class is the
program's top level or the builtin `Object`. A first, broader gate emitted two
class-constant programs that then DIFFed (a class-body constant is NOT top-level
by this scan), so the context check was tightened before landing.

## Result

Manifest delta exactly ONE program: `test_const_defined_deferred_early`
BUILDFAIL→**PASS**, byte-identical to CRuby (`false`, `true`). No PASS
regression, no new DIFF. Gate green (manifest PASS, inventory PASS at 32 rows,
ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,658 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 261 / REFUSED 7,207** (the DIFF count includes
iteration 750's `test_case_when_matcher_any_subject`, whose row is owed at
adoption).
