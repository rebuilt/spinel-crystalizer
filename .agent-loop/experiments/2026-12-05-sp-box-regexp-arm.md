# The `sp_box` foreign-kind arms: a gated `Regexp` arm

Item: the `sp_box` foreign-kind arms (STATE `## NEXT`, iteration 28). Five
BUILDFAIL programs have a first error "expected argument #1 to 'sp_box' ... not
<KIND>". Survey over `.agent-loop/corpus/20261205-013624/work`:

| program | first `sp_box` operand type |
|---|---|
| `test_class_object_dispatch_order` | `(A.class \| B.class)` |
| `test_coerce_factory_and_explicit_call` | `SpRational` |
| `test_issue_3187` | `(Char \| String \| Nil)` |
| `test_raise_boxed_cause` | `Exception` |
| `test_regexp_hash_flags` | `Regex` |

## Hypothesis

Each arm alone lands the program on its next seam. Hand-patching the emitted
`.cr` (a `def sp_box(v : KIND) : SpValue` before the Ruby-rendering seam) and
building/running against CRuby:

- `Regex` -> **build + byte-identical PASS** (all seven lines).
- `Char` (as `v.to_s`) -> builds; then `t =~ /\A\d/` on the boxed value answers
  nil, so every token renders "OP": the next seam is `SpValue#=~`, a separate
  rung.
- `Exception` -> builds; then `f.cause.message` raises `NoMethodError` because
  the `cause:` model does not follow the box. Wrong answer, no.
- `SpRational` -> builds; then `10 + Fac.new(Rational(3,2))` is `Int64#+` with a
  `Fac` operand: Ruby's `coerce` protocol, a separate rung.
- `Class` (a union of metaclasses) -> builds via `sp_box(v : Class)`; then
  `model.sp_send("hydrate", ...)` raises `undefined method 'hydrate' for SpBox`:
  the boxed class-value dispatch model, a separate rung.

Conclusion: only the `Regex` arm is inside this rung. The other four are
BUILDFAIL->DIFF/BUILD if landed, i.e. hidden divergences, so they stay refused
and are recorded in BLOCKERS.

## Why the arm must be GATED

`CR_RUNTIME` is emitted for every program, so an unconditional overload would
move all 2,852 emitted files. Instead the emitter notes `uses_box_regex` when a
value the emitter boxes has analyzer kind `TY_REGEX` (`cr_emit_boxed`), and at
the four hash-store arms whose runtime helper boxes both operands
(`cr_local_dflt_box_hash`, poly hash parameter, poly store, global boxed-hash
store). The overload is appended after `CR_RUNTIME` only then.

## Measurement

- `scripts/crystal_emission_manifest.sh check`: exactly ONE changed row,
  `test_regexp_hash_flags`.
- target: `crystal build --release` rc 0 and stdout byte-identical to CRuby
  (`false/true/false/true/2/1/2`).
- the boxed-key structural-equality caveat does not apply here: the program's
  `h = { /ab/ => 1 }` is emitted as the concrete `Hash(Regex, Int64)`, whose
  generic `sp_hash_store_any` arm stores natively. A regex that is a KEY of the
  `Hash(SpValue, SpValue)` carrier itself would still compare by identity
  through `SpValue#==`; no corpus program emits that shape (the manifest delta
  proves it), and it is the parked structural-equality item.

## Result

Landed: `uses_box_regex` + the gated arm. `test_regexp_hash_flags`
BUILDFAIL -> PASS. The four sibling arms are parked with the measured next seams
above.
