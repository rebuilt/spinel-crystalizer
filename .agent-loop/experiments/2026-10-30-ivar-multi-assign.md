# A multi-assign to instance variables (iteration 313)

## Hypothesis

The sole-obstacle survey lists `a multi-assign with a non-local target` for 16
programs, and the common shape is `@a, @b = rhs`: Crystal's own multi-assignment
accepts ivar targets and indexes an Array RHS, as Ruby does. The emitter
required LOCAL targets.

## Change

A MultiWriteNode whose targets are all instance variables, with no rest/post
target and an RHS that is a call or an array literal, is emitted as the native
`@a, @b = <rhs>`. Everything else (a control-expression RHS, a class variable, a
rest/post split) keeps the named refusal.

The first cut also took a control-expression RHS (`@a, @b, @c = unless c ...
end`) and that program then raised IndexError at run time (Crystal's
multi-assign from a since/unless expression does not index the same way), so the
RHS kinds are narrowed to the ones measured clean.

## Result

The manifest delta is exactly one program:

```
REFUSED -> PASS  test_issue_3273
```

No PASS lost; the ledger and the full gate are green. Expected at HEAD: **PASS
1,209**, DIFF 58, BUILDFAIL 347, REFUSED 6,323.
