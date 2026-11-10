# `BasicObject#instance_eval` / `#instance_exec`

Date 2026-11-10 (iteration 872). Frontier: the BUILDFAIL survey singleton
`undefined method 'instance_eval' for Nil` (`test_issue_2956`, an 8-line
program).

## Hypothesis

Ruby rebinds `self` to the receiver inside an `instance_eval` block and also
hands `instance_exec`'s arguments to the block parameters; Crystal has neither
method, so the call was a build error. A block that reads neither an instance
variable nor (after substitution) anything unreachable can be emitted inline.

## Probes

1. `(begin; t = recv; <body>; end)` evaluates the body as a value; a typed lambda
   `->(y : Int64) { <body> }.call(5)` binds `instance_exec`'s arguments.
2. Substituting the receiver's temp for `self` is exact for `5.instance_eval { self }`
   (`5 * 2` → `10`), and the receiver must be evaluated once, so a temp is used.
3. A block that reads `@v` cannot be rebound (Crystal's `@v` names no owner):
   probed and refused by name, as are an optional/rest parameter, an arity
   mismatch, a string form and an argument type `cr_map_type` cannot spell.
4. A receiverless `instance_eval` (implicit self) is still refused earlier as
   "not in the Crystal subset"; the corpus's such programs stop on Array/Hash/
   String SUBCLASS support anyway (`arysub_instance_eval_*`).

## Change

`CrGen.self_subst` (a spelling used by the `NK_SelfNode` arm, NULL everywhere
else) plus a call arm for `instance_eval` (no arguments) and `instance_exec`
(1–4 arguments) with a block: the receiver goes into a temp, the block body is
emitted with `self` spelled as that temp, and `instance_exec` wraps it in a
lambda over the arguments whose parameter types come from the analyzer.

## Result

`test_issue_2956` BUILDFAIL→**PASS**, byte-identical to CRuby (8 lines,
including the `rescue $!.class` forms and `5.instance_eval { self }`). Manifest
delta is exactly that program; the program's ivar-reading sibling is refused by
name. Expected next adoption: PASS 1,790, BUILDFAIL 180, REFUSED 7,155.
