# A splat argument is not an omitted argument (iteration 311)

## Finding

`f(*[1, 2])` on a two-parameter method emitted

```
raise ArgumentError.new("wrong number of arguments (given 1, expected 2)")
```

a WRONG answer: the arity fold counts the splat node as one argument, sees
`argc < nrequired` and folds Ruby's omission raise. Ruby calls the method with
the two spread elements.

Two probes confirmed the shape: `p two(*[1, 2])` prints 3 in Ruby, and Crystal
accepts a literal-array splat only as a TUPLE (`two(*{1, 2})`), while a runtime
Array splat is rejected even for a variadic callee
(`argument to splat must be a tuple, not Array(Symbol)`).

## Change

The arity fold skips any call with a splat argument (a splat can supply the
missing parameters). The call then takes its normal path: a runtime Array splat
hits the named `SplatNode` refusal, and a literal-array splat would need the
`*{...}` tuple spelling — measured separately and NOT shipped here: that arm
turned `test_boxed_reader_named_like_time_method` into a DIFF and gained no
PASS.

## Result

Measured: the manifest delta is one program,
`test_splat_into_fixed_arity_builtin`, BUILDFAIL→REFUSED (its wrong raise is gone
and its splat is now an honest refusal). No PASS lost; the gate is green.
Expected at HEAD: **PASS 1,208**, DIFF 58, BUILDFAIL 347, REFUSED 6,324.
