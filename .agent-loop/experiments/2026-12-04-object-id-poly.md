# `.object_id` on a POLY/union receiver (phase n256)

## Item

The BUILDFAIL survey over run `20261204-150030` named
`test_object_id_boxed_immediate` with `undefined method 'object_id' for Bool`
at a mixed literal read through `each` / `each_with_index`. The emitter already
carries the Ruby-faithful `sp_object_id` overload set (Nil=4, Bool 20/0,
Int 2n+1, Float/Symbol by hash, generic `object_id`), but only emitted it for a
statically known receiver kind; a POLY/UNKNOWN receiver kept the plain spelling,
so Crystal had to find `object_id` on every union member.

## Hypothesis

Routing a POLY/UNKNOWN receiver's zero-argument `object_id` through the helper
should fix the program and agree with the native spelling elsewhere.

## Measurement

Baseline over the 35 corpus programs that mention `object_id`
(`crystal_corpus.sh`, 8 jobs): 8 PASS / 26 REFUSED / 1 BUILDFAIL.

### Trap 1 — a union argument selects the generic overload

Reusing `sp_object_id` for the POLY receiver did not compile:

```
Error: undefined method 'object_id' for Bool
(compile-time type is (Bool | Float64 | Int64 | Symbol | Nil))
    def sp_object_id(x) : Int64; x.object_id.to_i64; end
```

Crystal does not split a union argument across the restricted overloads; it
picks the unrestricted generic arm for the whole union. A run-time dispatcher
(`sp_object_id_any`) was added instead: an unrestricted parameter, then
`case x when Nil/Bool/Int/Float/Symbol` with the same formulas, and `else
x.object_id`. The `sp_object_id_boxed(SpValue)` helper's own `else` arm now uses
it too (its `raw` is also a union).

### Trap 2 — `nil.object_id` is 4, not NoMethodError

`n = nil; p n.object_id` was emitted as
`sp_nil_recv(n, "object_id").object_id()`, i.e. the nil receiver was narrowed
through the runtime's NoMethodError raiser. Ruby's `NilClass#object_id` is 4, so
the `object_id` arms now emit their receiver through
`cr_emit_recv_nil_answer` (cr_emit_recv minus the nil assertion). The ambient
`nil_ok` is deliberately NOT set: doing so leaked into nested index reads and
turned `[1][0]` into `[1][0]?`.

## Result

After both pieces: 9 PASS / 26 REFUSED / 0 BUILDFAIL — exactly one transition,
`test_object_id_boxed_immediate` BUILDFAIL→PASS, byte-identical to CRuby
(18 output lines). 0 PASS regressions, 0 new DIFF over the family.

Manifest delta is exactly three programs: the target, and the two baselined
PASSes whose helper text changed (`test_object_id_symbol_distinct`,
`test_strbuf_object_id`); both were re-run and held PASS.

Gate: `crystal_agent_gate.sh` green (agree=177). Counts at HEAD: 2,656 PASS /
DIFF 38 (1 owed from n254) / EXITDIFF 2 / BUILDFAIL 140 / REFUSED 6,323.

## Conclusion

Landed. The `sp_object_id_any` dispatcher is the pattern for the other
"helper exists but a union argument picks the generic arm" sites; next, the
same reasoning applies to `message` on a POLY/UNKNOWN receiver, which can reuse
the existing gated `sp_exc_message_any` (Exception arm answers, generic arm
raises Ruby's NoMethodError).
