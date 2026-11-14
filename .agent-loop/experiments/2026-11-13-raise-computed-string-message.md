# 2026-11-13 — `raise <computed String value>` answers Ruby's RuntimeError (iteration 1)

## Hypothesis (from iteration 33's exposure)

The `raise` arms wrapped only a String LITERAL in `RuntimeError.new(...)`. A
COMPUTED String went to Crystal's `raise(value)`, which

- for the mutable `SpStr` does not compile at all
  (`expected argument #1 to 'raise' to be Exception or String, not SpStr`), and
- for a plain Crystal String raises the bare `Exception` where Ruby raises
  `RuntimeError` (a latent divergence: `rescue RuntimeError` misses it and
  `e.class` renders `Exception`).

Ruby's rule is the same as for the literal: a one-argument `raise` whose
argument is a String raises `RuntimeError` carrying it.

## CRuby probe — the rule and its nil corner

```
ruby -e 'begin; raise nil; rescue => e; p [1, e.class, e.message]; end'
[1, TypeError, "exception class/object expected"]     # NOT RuntimeError
[2, RuntimeError, "a"]     # raise x  with x a String
[3, RuntimeError, "hi"]    # raise s  (local)
[4, RuntimeError, "mut"]   # raise b  (b = +"mut")
[5, ArgumentError, "mut"]  # raise ArgumentError, b
```

So the message conversion is `to_s` (Ruby's `Exception` stores the object and
`#message` renders it; a String stays itself, the `SpStr` answers its content)
and a NIL argument is Ruby's TypeError, not a `RuntimeError` with "".

## Why no static "definitely not nil" gate

The first version guarded the arm on `cr_recv_is_nilable` + `cr_value_may_nil_static`
and emitted `RuntimeError.new((expr).to_s)`. `test/nilprobe`:

```ruby
x = ENV["K"] ? "a" : nil
raise x
```

The analyzer types that local as a String (so `comp_ntype` is `TY_STRING`) and
neither nilability predicate sees the ternary written into it, so the arm fired
and the emitted program answered `["RuntimeError", ""]` where CRuby answers
`["TypeError", "exception class/object expected"]`. Proving non-nil would mean
classifying every producer (a call tail, an ivar, a hash read), so the arm
instead TESTS nil at run time, like `cr_emit_raise_class_value` already does.

## Hand-patch measurement (iteration 33's claim, confirmed)

Wrapping the three sites of `test/ensure_keeps_string_raise_message` —
`raise(SpStr.new("bad"))`, `raise(SpStr.new("plain") + "!")`, and the
two-argument message `ArgumentError.new(SpStr.new("arg"))` — in
`RuntimeError.new(<expr>.to_s)` builds and is byte-identical to CRuby.

## The form actually shipped, verified as a program

```crystal
begin
__sprs0 = <message expr>          # evaluated once, as Ruby does
if __sprs0.nil?
  raise(TypeError.new("exception class/object expected"))
else
  raise(RuntimeError.new(__sprs0.to_s))
end
end
```

`class TypeError < Exception` comes from the existing
`uses_class_render_type_error` gate. Built and compared against a live CRuby:

```
probe.rb   (raise s / String.new / s + "!" / ArgumentError, String.new /
            a String|SpStr method tail)          -> byte-identical
nilprobe   K unset (x is nil)                    -> byte-identical (TypeError)
nilprobe   K=1     (x is "a")                    -> byte-identical (RuntimeError)
ensure_keeps_string_raise_message                -> byte-identical
```

The dead `nil?` branch compiles for a definitely-String value (`Object#nil?`),
and `to_s` resolves on every member of a `String | SpStr` union, so one spelling
covers the definite, the mutable and the union case with no classification.

## Manifest

`crystal_emission_manifest.sh generate`: delta is exactly ONE program,
`test_ensure_keeps_string_raise_message` (2,100 emitted, 9,159 programs). No
other corpus program spells a computed-String `raise`, so nothing else can move.

## Conclusion

Land the arm (one-argument computed message plus the two-argument message of a
`raise Cls, msg` whose message is a mutable String): 1 BUILDFAIL→PASS, no new
DIFF, no other program's emission touched. `raise nil` (a literal nil) is left
to its own path; the union case is now correct at run time.
