# instance_exec auto-splat, bare receiver calls, and the two refusals they exposed

Date: 2026-11-17 (driver iteration 23, Item E slice 3(a))

## Hypothesis

`test/instance_exec_autosplat` refuses only because the arm's
`pn >= 2 && nvals == 1` gate rejects any value that COULD be an Array
(`cr_ie_scalar_value`). Ruby's block auto-splat spreads a single Array over
two or more parameters, so a statically KNOWN array literal whose length
covers every parameter can bind element i to parameter i.

## Measurements

```
bin/spinel --target crystal test/instance_exec_autosplat.rb -S
  # before: unsupported=5, first at line 22
  # after the splat binding alone: unsupported=2, first "method 'base' is not
  # in the Crystal subset" at line 22
```

The second obstacle was NOT the arity: iteration 22's note claimed a bare call
to the receiver's own method already worked, but `cr_user_method_ok_own`'s
`bare` branch only accepted a top-level def (`class_id == -1`) or a def on
`g->cur_class`, and a block spliced into a top-level statement has
`cur_class == -1`. The emission-site prefix (`g->self_subst`) was in place; the
allowlist gate in front of it refused first.

Trap found while wiring that: `CrGen.self_subst_class` is never initialised
(zero-filled), and class index 0 is a real class, so a bare
`g->self_subst_class >= 0` test is TRUE outside the arm and turns unrelated
programs' `fail` calls into "user methods" (`test_fail_diverges_like_raise`,
`test_poly_to_s_base_user_to_s` changed their emitted `.cr` without being in the
family). The condition must be `g->self_subst && g->self_subst_class >= 0`.

## Emission shape

```
->(x : Int64, y : Int64, z : Int64) { … }.call(__spie0a0[0], __spie0a0[1], __spie0a0[2])
```

Element reads are in-range because the literal's static length is checked
`>= pn`; any other Array-capable value keeps the refusal (the nil-extension
rung is not entered).

## Exposure: two programs the widened arm cannot answer honestly

With the bare-call gate relaxed, `test_instance_exec_break` and
`test_instance_exec_next` moved REFUSED -> BUILDFAIL (a `break`/`next` in the
block answers from the block, which the emitted lambda cannot express) and
`test_method_version_instance_eval` moved REFUSED -> **DIFF** (Crystal keeps one
definition per name in a reopened class, so the block printed the LAST version
at every call site: `2,2,21,41,…` instead of `1,2,11,31,…`).

`cr_ie_bare_calls_ok` now refuses a block containing `NK_BreakNode`/
`NK_NextNode` and a bare call naming a method its receiver's chain defines
TWICE in the SAME class (a redefinition Crystal cannot version). The same name
in other classes is fine — `recv.m` dispatches on the receiver's class, exactly
like Ruby's rebound self — which is why a `Scope.versioned` test was wrong: that
flag is set for the name in ANY class, and refused `test_instance_exec_nested`
(a `val` on both Outer and Inner, one version each).

## Result

* family: 146-program `instance_eval`/`instance_exec` subset, 9 PASS / 137
  REFUSED at HEAD -> **20 PASS / 126 REFUSED**, 0 BUILDFAIL, 0 DIFF (the old
  binary re-run over the 11 gainers reads REFUSED for all 11).
* manifest delta: exactly 11 newly emitted programs, all in the family.
* 2 BUILDFAIL exposures and 1 DIFF avoided by the two new refusals; no new
  inventory row is owed.

HEAD after the step: PASS 2,075 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 110 /
REFUSED 6,940.
