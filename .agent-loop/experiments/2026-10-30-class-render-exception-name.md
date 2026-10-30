# `.class.to_s`/`.name` rendering and the exception name (iteration 283)

## Hypothesis

The last diff in `test_error_protocol_edges` is `e.class.to_s`: the emitter only
routed `.class` through `sp_class_of` inside a `p`/`puts`/`print`/`pp` argument
(`cur_ctx.class_render`), so `e.class.to_s` inside a method body emitted raw
Crystal `e.class().to_s()` and printed `DivisionByZeroError` where Ruby answers
`ZeroDivisionError`. Extending the shim to a `.class` whose value is rendered by
`to_s`/`name`/`inspect` should fix it, and it also un-refuses programs whose only
obstacle was a `.class` read in that position.

## Probe / design

Crystal raises `DivisionByZeroError` where CRuby raises `ZeroDivisionError`
(the rescue mapping already treats them as the same condition). Extending the
unconditional `sp_ruby_class_name` would change the prelude text of all 1,537
emitted programs, so the mapping lives in a conditional helper instead:

```
def sp_class_of_exc(x) : SpClassName
  n = sp_ruby_class_name(x)
  SpClassName.new(n == "DivisionByZeroError" ? "ZeroDivisionError" : n)
end
```

The `.class` arm now emits it when the value is rendered: the existing
`p`/`puts` context, or a parent call node that is `to_s`, `name` or `inspect`
with the `.class` as its receiver and no arguments/block.

## Result

Measured over the 71 programs whose emission changed (68 renames of
`sp_class_of` to `sp_class_of_exc`, 3 newly emitting):

```
DIFF    -> PASS  test_error_protocol_edges
REFUSED -> PASS  test_initialize_override_param_inference
REFUSED -> PASS  test_yield_value_per_site
REFUSED -> DIFF  test_qualified_class_ruby_name
```

The new DIFF is structural (inventoried at the next full run): its nested class
`Brainfuck::Array` is emitted as `Brainfuck__Array`, so `.class.name` renders
`Brainfuck::Brainfuck__Array` where Ruby answers `Brainfuck::Array`. The
`__`-flattened name is the emitter's internal spelling and has no runtime
back-mapping. No PASS lost. Expected at HEAD: **PASS 1,163**, DIFF 57,
BUILDFAIL 318, REFUSED 6,399.
