# A nilable `hash` reader: TypeError at the read (iteration 350)

## Hypothesis

`test_hash_reader_as_key` fails INSIDE Crystal's own `Hash#hash`
(`key.hash.to_u32!`, "undefined method 'to_u32!' for Nil"): a class with
`attr_reader :hash` over an ivar the program passes literal nil to declares the
slot `Int64?`, and Crystal's stdlib needs a non-nil `hash`. CRuby instead raises
`TypeError` at the key use (probed: the program's `rescue` prints `"TypeError"`).

## Experiment

Emitting the reader as

```crystal
def hash
  @hash || raise TypeError.new("nil can't be coerced into Integer")
end
```

(with `uses_class_render_type_error` set, so the class is declared in the
post-body prelude) makes the program BUILD and RUN: the nil case now raises
Ruby's class at the same point, and the `rescue` prints the same answer.

It still diverges: `g[R.new(5)]` answers nil where CRuby answers `:b`, because
Crystal's Hash looks a key up with `==` where Ruby uses `hash` + `eql?` — the
parked container-semantics rung (the program defines `eql?` and a `hash`
reader). Manifest delta is exactly that one program, BUILDFAIL→DIFF: no PASS and
a new DIFF, so it is reverted (it belongs with the eql?-Hash rung).

## Result

No source change. Counts hold: PASS 1,243 expected, DIFF 66, BUILDFAIL 316,
REFUSED 6,312.
