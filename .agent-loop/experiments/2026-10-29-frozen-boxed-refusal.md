# `frozen?` on a boxed value: a named refusal

Date: 2026-10-29 (iteration 242)
Frontier item: STATE "Next item" — `sp_send_any` has no `frozen?`, the last of
iteration 234's converted gaps (`test_string_to_s_store_boxed_local`, the
inventoried `frozen-state` DIFF).

## Hypothesis

The program needs CRuby's frozen state (`nil.to_s` is a frozen `""`, a
String's `to_s` is not), which this backend does not model. The emitted call
reached the boxed dispatch instead of a refusal, so it died at run time.

## Experiment 1 — what the DIFF actually does

```ruby
def store(value)
  h = {}
  h["k"] = value.to_s
  h["k"] << "!" unless h["k"].frozen?
  h
end
p store(+"abc"), +"abc"
p store(nil)
```

The hash holds `SpValue`s, so `h["k"].frozen?` lowered to
`sp_send_any(..., "frozen?")`, whose arm table has no `frozen?` and raised
`ArgumentError` at run time. A real fix needs a frozen bit on every string value
(`nil.to_s` frozen, `String#to_s` not, literals frozen unless `+""`), i.e. the
frozen-state model that made iteration 168 and 203 park `freeze`/`frozen?`.

## Experiment 2 — the honest step

The per-type missing-method table already refuses `frozen?` for a concrete
receiver ("Crystal has no frozen?"). The boxed-dispatch arm did not consult it, so
a `frozen?`/`freeze` on a boxed value now gets the same line-anchored refusal
before the dispatch seam. Manifest delta is exactly the one program:
DIFF → REFUSED, no PASS change, no other program's emission.

A partial model (folding `frozen?` to false) was rejected without measuring: it
would answer true/false wrongly for `nil.to_s` and for literals, i.e. exactly the
divergence this program exists to pin.

## Result

Expected at HEAD: **PASS 1,114**, DIFF 70, BUILDFAIL 335, REFUSED 6,418. The
`test_string_to_s_store_boxed_local` inventory row is now stale and must be
removed at the next adoption.
