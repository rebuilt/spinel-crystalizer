# Rest parameters: measured and reverted. `frozen?`: static answer landed

Date: 2026-11-02 (iteration 480). Frontier: rebuilt from the corpus run's own
first-obstacle logs, because STATE's top item (the element-read SpStr fact) had
reverted twice.

## Frontier re-measurement (cheap, from the existing run)

The `.emit` logs of run `20261101-193803` carry each REFUSED program's FIRST
reason. Clustering those lines gives the first-obstacle histogram (9,159
programs, 7,338 refused):

```
 828  an instance variable with a poly/unknown type
 729  a side-effecting statement in a class/module body
 551  keyword/rest parameters
 321  a yielding method ... call on a poly (union) receiver
 170  method '<<' is not available on this receiver (immutable String)
 156  a lambda/proc
 132  the exception class 'NoMethodError' ...
 130  method 'proc' is not in the Crystal subset
 125  a `super` in a class whose superclass has no superclass
 108  a keyword-argument hash in a positional position
```

`only` (the real PASS upper bound) was measured for the interesting buckets by
re-running the emitter with `SPINEL_CRYSTAL_WHYS=1` over just those programs:

- **keyword/rest parameters: 540 of 551 have it as their ONLY obstacle** — by
  far the largest genuine rung on the board.
- freeze/frozen?: **133 of 133** (whole bucket is sole-obstacle).

## Experiment 1 — rest parameters (`*args`): two PASSes, eleven exposures, REVERTED

Built: a rest parameter is emitted as Crystal's own splat under a synthetic name
and rebound at the top of the body to the Array the analyzer types it as
(`TY_POLY_ARRAY`): `r = __sp_splat_r.map { |e| sp_box(e) }`. Keywords,
keyword-rest and post-rest params keep the refusal. A user-method call with a
splat argument is already refused by name (`SplatNode`), so no new call-site
seam was needed for this shape.

Measured over the 157 programs whose def shapes are rest/plain/optional only:

```
PASS         2   (test_splat_heterogeneous_call, test_splat_into_zero_arity_builtin)
DIFF         1
BUILDFAIL   11   REFUSED -> BUILDFAIL
BUILDTIMEOUT 5   (64+-argument calls: Crystal's type inference over the splat tuple)
REFUSED    139
```

The eleven build failures are the NEXT seams, now visible: `Array#index` with no
argument, `Tuple#last(n)` on a 64-element tuple, `Array.new` generic inference,
`sp_store_any(Array(Int64), String)`. Reverted: +2 PASS for 11 new BUILDFAILs and
5 timeouts is the same trade iteration 478 rejected (2 PASS / 7 exposures), and
M3 is a zero-BUILDFAIL milestone.

Recorded for a next attempt: the def-side binding works and is sound; what the
rung needs is the 64+-argument and Tuple-arithmetic tail handled first (or a
gate that keeps a rest-parameter program refused while any of those seams is
still reachable).

## Experiment 2 — `frozen?`: a static answer, landed

Ruby's `frozen?` is true for an immediate value and for an object some `freeze`
call froze. A probe of the kinds (CRuby 4.0.6) gives the static facts:

```
1.frozen? :a.frozen? nil.frozen? true.frozen? 1.5.frozen? (1/2r) (Complex) -> true
[1] {} Time.now RuntimeError.new "aab".match(/a/) proc {} Object.new          -> false
(1..2) /a/  "banana" (frozen_string_literal)                                  -> true
"plain literal"                                                              -> false
```

So the emitter answers `frozen?` when the program contains NO `freeze` call and
no user `freeze` method (a program-wide pre-scan), for every receiver kind whose
answer is then static. Excluded, because their frozenness is per-value and not
tracked: String (Spinel's own literal model freezes literals, CRuby only under
`# frozen_string_literal: true`, and the parser option is forced on for every
file, so the pragma is not observable), Range and Regexp (their LITERAL forms are
frozen at creation; `dup`/`Regexp.new` are not), poly/unknown types (may hold an
immediate), and boxed receivers.

Measured over the 50 `frozen?`-sole-obstacle programs:

```
PASS        1   test_issue_3004
BUILDFAIL   2   test_array_new_bare_receiver, test_poly_str_hash_keys_boxed (next seams)
REFUSED    47   (String and boxed receivers keep the named refusal)
```

Manifest delta is exactly those three programs — no other program's emission
changed, so no baselined PASS can move. Gate green (JOBS=12, ledger agree=107
refuse=19 diverge=2). Expected at HEAD: **PASS 1,418, DIFF 88 (2 fixable),
BUILDFAIL 316, REFUSED 7,335**.
