# A plain union user-method dispatch is too broad; element-kind gates are the way

Iteration 649 (2026-11-04). No source change: the attempt was built, measured,
and reverted.

## The item

`test_user_method_shared_builtin_name`: `f2 = box[0]` where
`box = [Frag.new("abc"), "just a string"]` has the emitted type
`Frag | String`; `f2.replace("sel") { }` (and the no-block form) is a call on
that union, and Frag's own `replace` is the target. Crystal has no `replace` on
the union.

## Attempt

A raw-union arm dispatched a call-with-block on a user class that owns the
name:

```
(case __cr_um0 = f2
 when Frag then __cr_um0.replace("sel") do ... end
 else raise NoMethodError.new("undefined method 'replace' for an instance of #{...}") end)
```

It fixed the block call (the next error was the no-block call), but the
targeted 9-program run REGRESSED two baselined PASSes to DIFF
(`test_chain_append_captured_strbuf`, `test_inlined_method_celled_local`) and
exposed three BUILDFAILs as DIFF: a plain union may hold a builtin whose own
method is the right answer (`Array#replace` for `arrs[1].replace([3,4])`), and
the else arm raises instead. Reverted.

## Conclusion

The dispatch must know the union's ELEMENT KINDS (emit a branch per kind: the
user class AND the builtin arms), which is the boxed/kind-dispatch model, not a
single class-name test. For the IO family specifically, a narrower
`is-an-io-element` predicate (an index read of an array literal of IO
constants, or an `IO.pipe` pair element) can safely gate `putc`/`write`/`read`
without the broad `TY_POLY` gate that regressed two programs in iteration 646.
The tree is left at HEAD.
