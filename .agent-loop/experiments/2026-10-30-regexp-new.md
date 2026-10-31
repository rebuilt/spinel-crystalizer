# `Regexp.new` / `Regexp.compile` (iteration 317)

## Hypothesis

28 sole-obstacle programs name the constant `Regexp` (`Crystal spells the class
Regex; there is no Regexp`), and the bucket is dominated by
`Regexp.new(pattern)` / `Regexp.compile(pattern)`. Ruby's constructors take a
String and answer a regexp; Crystal's `Regex.new` is the same construction, and
the emitter already writes regexp LITERALS with the identical dialect handling
(only the delimiter is escaped).

## Change

An arm maps `Regexp.new(<one argument>)` and `Regexp.compile(<one argument>)`
(one-argument String forms) to `Regex.new(...)`, and `x.is_a?(Regexp)` to
`x.is_a?(Regex)`.

## Result

Measured over the 14 programs whose emission changed:

```
REFUSED -> PASS       5  (interp_call_arg_root, regexp_eql_hash_by_source,
                          regexp_local_if_else_union, regexp_lookbehind_alternation,
                          regex_value_as_match_arg_object_recv)
REFUSED -> BUILDFAIL  3
REFUSED -> DIFF       6  (regexp dialect: control escapes, empty-group
                          quantifiers, catchable RegexpError, POSIX classes,
                          unsupported escapes)
```

The six DIFFs are the documented regexp-dialect family (the same differences a
regexp LITERAL has, already inventoried) — now visible for string-built
regexps and recorded for the next re-baseline. No PASS lost; the gate is green.
Expected at HEAD: **PASS 1,218**, DIFF 64, BUILDFAIL 350, REFUSED 6,305.
