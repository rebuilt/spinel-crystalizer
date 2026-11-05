# A bare `filter` call keeps the program's method, and a bare `select()` is qualified (1 BUILDFAIL→PASS)

Date: 2026-11-04 (iteration 663)
Item: `STATE.md` frontier (9), the BUILDFAIL frontier — the survey's singleton
`unexpected token: "("` (`test_inherited_cmethod_self_call_override`), a pure
emission (parse-error) defect rather than a semantic model.

## Three seams, measured in order

1. `p([to_s, filter, pick])` emitted `p([self.to_s(), select(), pick()])`:
   `filter` was renamed to Crystal's `select`, and a BARE `select()` parses as
   Crystal's channel-`select` keyword — `unexpected token: "("`.
2. After qualifying the call (`self.select()`), the call and the DEFINITION
   disagreed: `def self.filter` keeps its Ruby name while the call site was
   renamed, so `AddTest.select()` was `undefined method 'select'`.
3. After keeping the name for a class-value receiver, the BARE call inside the
   class method still renamed: `cr_user_method_ok` was called with `bare = 0`
   for a receiverless call, so it never looked at the enclosing class chain.

## Change

* `cr_emit_call`'s bare-call arm: when the emitted name is Crystal's `select`
  (the `filter`/`filter!` translation) and the enclosing method's class chain
  defines the Ruby name (singleton chain for a cmethod, instance chain
  otherwise), emit `self.select(...)` — a class's own method of the name.
* The `filter`/`filter!` translation: `cr_user_method_ok(..., recv < 0)` so a
  receiverless call consults the enclosing class chain, and a CONSTANT (class
  value) receiver consults the named class's singleton/instance chains (the
  analyzer types a class constant as a class, not as an instance, so the
  existing instance lookup missed `def self.filter`).

## Validation

* `test_inherited_cmethod_self_call_override` is byte-identical to CRuby (all
  ten lines, the inherited singleton overrides included).
* Manifest delta is exactly one program (the target), so nothing else in 9,159
  can move; a 36-program filter/select/cmethod/inheritance subset reports
  exactly `test_inherited_cmethod_self_call_override: BUILDFAIL → PASS` and **0
  regressions**.
* Gate green (`JOBS=12`; ledger agree=107 refuse=19 diverge=2).

Counts at HEAD: **PASS 1,573 expected / DIFF 32 / BUILDFAIL 280 expected /
REFUSED 7,272**. No inventory row (the target was a BUILDFAIL).

## Measured dead ends this iteration

* `test_string_multiply_overflow`: the LIVE oracle raises `NoMemoryError` for
  `"x" * (1<<60)` on this Ruby, while the pinned `.expected` says
  `ArgumentError: string size too big` — the row is an oracle drift, not an
  emitter bug (the message text is Crystal's, but no faithful emission can make
  the live oracle produce the pinned text).
* `test_float_pow_negative_fractional`: live CRuby 4.0 answers a COMPLEX
  (`(0.0+1.4142…i)`) for `(-2.0) ** 0.5`, and Crystal has no `Math::DomainError`
  constant at all; the pinned `.expected` (`Math::DomainError`) matches neither.
* `test_poly_string_count_object_count`: `x.count` on the poly element emits
  `x.count()`; Crystal's own `String#count` cannot be called with zero
  arguments (a stdlib compile error inside `string.cr`), and the union's other
  arms need different arities — the per-kind dispatch model.
