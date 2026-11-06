# A top-level `def Klass.m` reopens its class; `const_get` dispatches the
program constants (iteration 749, 2026-11-05)

## Item

The union-member rung is parked (measured again in iteration 748), so the next
bounded refusal was taken: `test_const_computed_deferred`, where
`def Object.read(name) = const_get(name)` must be a method ON Object and the
dynamic constant lookup must answer `:A`.

## Measurement

- `def Object.read` is a `DefNode` with a `receiver` ref. The emitter's Pass 1
  emitted it as a bare `def self.read` at the TOP LEVEL (main's metaclass), so
  `Object.read(:A)` was "undefined method 'read' for Object.class".
- The body's `const_get(name)` has a computed Symbol (a parameter), not a
  literal, so a static fold does not apply; the program's only constant is
  `A = 1`.

## Change

1. Pass 1's top-level `DefNode` arm wraps a def whose scope has a `class_id`
   AND whose receiver is a CONSTANT naming that program class (or a builtin
   reopened class) in `class <emitted>` / `module <emitted>`. A def on an
   object's singleton (`def M.===`) keeps the old path — measured: wrapping
   those moved `case_when_matcher_any_subject` from BUILDFAIL to a DIFF (the
   hoisted singleton method observed by an earlier statement).
2. `const_get(:LITERAL)` folds to the program constant's emitted spelling
   (`cr_const_get_literal`); a computed name is emitted as the gated
   `sp_const_get(n : Symbol) : SpValue`, one arm per literal-named program
   constant (qualified through its class where it sits), and Ruby's NameError
   otherwise.

## Result

Manifest delta 3 programs, all gains, byte-identical to CRuby:

- `test_const_computed_deferred` BUILDFAIL→**PASS**
- `test_external_singleton_def` BUILDFAIL→**PASS**

with `test_const_defined_deferred_early` kept at BUILDFAIL (its next seam).
The stricter receiver gate avoids the `case_when_matcher_any_subject`
BUILDFAIL→DIFF that the unguarded wrapper produced. No PASS regression, no new
DIFF. Gate green (manifest PASS, inventory PASS at 32 rows with the stale
`display` row, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected:
**PASS 1,655 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 264 / REFUSED 7,207**.
