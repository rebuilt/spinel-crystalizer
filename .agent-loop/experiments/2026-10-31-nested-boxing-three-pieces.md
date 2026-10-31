# Iteration 398: nested-class boxing plus boxed `.class` still needs a third piece (reverted)

## Hypothesis

Iteration 397 measured two pieces for `test/subclass_ctor_local_beside_path_new`:
top-level `sp_box` overloads for nested classes, and a `.class` unbox for a
boxed value. Implement both together and the program should pass.

## Experiment

1. The top-level overload post-pass (named `N::Doc` through
   `cr_emitted_class_name`, with the constant-segment validity check) and
   `cr_node_is_spvalue` added to the `.class` boxed arm: the program builds, and
   the SECOND `f.d.class` spelling (`N::Doc.new.frag.d`) now emits
   `sp_class_of_boxed(...)` — but the first one, on a `MyFrag` local
   (`f.d.class`), still emits `sp_class_of_exc(f.d())` and answers `SpValue`.
2. `cr_scan_returns_boxed` also missed an ENDLESS def (`def d = @d` has no
   StatementsNode); routing the implicit-tail check through `cr_tail_stmt` marks
   `N::Frag#d` — yet the local-receiver call still does not resolve to that
   scope: `cr_callee_scope` for `f.d` with `f : MyFrag` (a subclass of `N::Frag`)
   does not answer the `N::Frag#d` key the marking was stored under.

## Result

Reverted; no source change. Three pieces are needed, not two: (a) the top-level
nested `sp_box` overload, (b) `cr_node_is_spvalue` on the `.class` arm, (c) the
inherited-getter callee-scope resolution for `returns_boxed` (a subclass
receiver must inherit the marking). (a) and (b) are measured working on the
non-local receiver.

## Conclusion

The item is a coordinated three-piece rung; landing (a)+(b) alone leaves the
first assertion wrong (`SpValue` vs `MyDoc`), a silent divergence. Recorded here
so the next attempt starts from the resolved-scope finding.

Counts hold: PASS 1,267, DIFF 66, BUILDFAIL 288, REFUSED 6,315.
