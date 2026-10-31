# A setter on a poly receiver (iteration 341)

## Hypothesis

`def set_x(obj, v); obj.x = v; end` called with `Foo` (which has
`attr_accessor :x`) and `Bar` (which has no `x`) emitted `(obj.x=(v))` and did
not build: `undefined method 'x=' for Bar`. Ruby raises NoMethodError on the
Bar call (the program rescues it) and stores on the Foo call.

## Fix

A poly receiver's setter dispatches per class, like the boxed dispatch seam
does for readers:

```crystal
(case obj
 when Foo then obj.x = v
 when Row then obj.status = v
 else raise NoMethodError.new("undefined method 'x=' for an instance of " + obj.class.to_s)
 end)
```

A class answers the writer either through `attr_writer`/`attr_accessor`
(recorded in `writers[]`) or through its own `def x=(v)` — both are collected,
walked over the program's classes. The arm requires a side-effect-free local
receiver (it is emitted once per arm) and is NOT triggered by a comparison
operator: the first cut matched `==`/`===`/`!=`/`<=`/`>=` (a name ending in
`=`) and turned three baselined PASSes into BUILDFAILs, so the character
before the `=` is checked.

## Result

Manifest delta is 9 programs (7 baselined PASS, 2 BUILDFAIL): all 7 PASSes hold
and `test_poly_attr_writer` is BUILDFAIL→**PASS**. No new DIFF. Expected at
HEAD: **PASS 1,243**, DIFF 66, BUILDFAIL 324, REFUSED 6,304.
