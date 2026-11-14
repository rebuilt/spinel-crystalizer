# 2026-11-13 — a bare `raise` outside a rescue clause (iteration 33)

## Hypothesis

Ruby's bare `raise` with no `$!` raises `RuntimeError` with the EMPTY message
(`e.class.to_s` = "RuntimeError", `e.message` = ""). CRuby's "unhandled
exception" line is only the default handler's stderr text (not compared), and
`RuntimeError.new` alone answers message "RuntimeError", so the spelling must be
`RuntimeError.new("")`.

`$!` is dynamic, so the arm may only fire where `$!` is statically nil: a
top-level statement, not inside a `def`, a block, a lambda or an `ensure` body,
and not lexically inside a rescue clause (`g->rescue_var`).

## First measurement (CRuby probes)

```
ruby probe.rb
["RuntimeError", ""]                 # top-level begin body
[:toplevel_begin, ...]               # re-raise inside the clause: ""
[:ensure_body, "RuntimeError", "orig"]  # ensure body, exception in flight
[:ensure_clean, "RuntimeError", ""]  # ensure body, nothing in flight (dynamic!)
[:proc, "RuntimeError", "boom"]      # proc defined at top level, called in a rescue
```

So an ensure body and any block/lambda body can see a non-nil `$!`; the arm is
gated accordingly (the gate keeps those programs REFUSED, not a wrong answer).

## Baseline and lift

Nine corpus programs mention the reason in run `20261113-134701` (all REFUSED):

```
test_bare_raise_in_ensure  test_ensure_keeps_string_raise_message
test_exception_empty_message  test_issue_3155  test_issue_3193  test_issue_3194
test_issue_3197  test_issue_3201  test_issue_3212
```

Implemented `cr_bare_raise_static()` (rescue_var + top-level scope + no
`DefNode`/`BlockNode`/`LambdaNode`/`EnsureNode` ancestor via `g->parent`) and the
`RuntimeError.new("")` spelling in `cr_emit_kernel_call`, through `sp_raise` when
`uses_exc_cause`.

Targeted run (`scripts/crystal_corpus.sh`, the nine files):

```
BUILDFAIL   test_ensure_keeps_string_raise_message   (raise <SpStr>)
BUILDFAIL   test_issue_3193                          (undefined constant OpenStruct)
BUILDFAIL   test_issue_3194                          (OpenStruct)
BUILDFAIL   test_issue_3197                          (OpenStruct)
BUILDFAIL   test_issue_3201                          (OpenStruct)
BUILDFAIL   test_issue_3212                          (maybe-nil String argument)
PASS        test_exception_empty_message
REFUSED     test_bare_raise_in_ensure                (raise in an ensure body)
REFUSED     test_issue_3155                          (raise inside a def)
```

`test_exception_empty_message` is byte-identical to CRuby (no `.expected` file;
compared against a live run). Only one of the nine was truly sole-obstacle:
iteration 32's "7 sole-obstacle" came from the run's FIRST-obstacle histogram.

The two remaining refusals are exactly the dynamic shapes the probe measured, so
the gate is proven: `bare_raise_in_ensure` must stay refused (the ensure's raise
re-raises the ArgumentError in flight), and `issue_3155`'s raise is inside a
method that a rescue could call.

## Cause-chain check

`raise` plus an `e.cause` read (`uses_exc_cause`) emits
`sp_raise(RuntimeError.new(""))` and agrees with CRuby.

## Conclusion

Land the arm: +1 PASS, six REFUSED→BUILDFAIL exposures at their next seam
(OpenStruct ×4, `raise <mutable String>`, a maybe-nil String argument), no new
DIFF. The exposures are honest next obstacles, not bare-raise bugs.
