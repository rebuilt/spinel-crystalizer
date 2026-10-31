# Iteration 397: nested-class `sp_box` overloads probed (reverted)

## Hypothesis

`test/subclass_ctor_local_beside_path_new` (REFUSED→BUILDFAIL at iteration 396)
fails on `@d = sp_box(d)` with `d : N::Doc`: `cr_emit_sp_box_overload` returns
early for a class with an enclosing module, so a namespaced class has no boxing
overload. Emitting one named through `cr_emitted_class_name` should fix it.

## Experiments

1. A namespaced class is emitted INSIDE its module (`module N; class Doc`), where
   Crystal turns a body `def` into a module INSTANCE method — so an overload
   emitted there is not a top-level `sp_box`. A probe (`module N; class Doc; end;
   def f(x : N::Doc); end; end`) confirms the module-body function is not
   callable as `sp_box`.
2. Emitting the overloads for nested classes at the TOP LEVEL (a post-pass after
   Pass 1, named `N::Doc`) makes the program BUILD; it then answers
   `SpValue` for `f.d.class` where CRuby answers `MyDoc` — the ivar is the boxed
   carrier, and a `.class` on a boxed value must unbox (`sp_class_of_boxed`),
   which the getter-returned receiver is not detected for.
3. A first cut also emitted an overload for a stdlib-collision-mangled name
   (`_Foo__Mutex`, not a constant) and regressed `test_class_named_like_native_class`
   PASS→BUILDFAIL; the segment validity check fixed that.

## Result

With the validity check the 56-program delta has no PASS regression, but the only
status movement over HEAD is `test/subclass_ctor_local_beside_path_new`
BUILDFAIL→**DIFF** — a NEW silent divergence (`SpValue` vs `MyDoc`). A new DIFF
is worse than the build error, so the change is reverted.

## Conclusion

Nested-class boxing needs two pieces together: the top-level `sp_box` overload (a
post-pass after Pass 1, named through `cr_emitted_class_name`, with the
constant-segment validity check) AND the boxed-value `.class` unbox for a
getter-returned receiver. The first is measured working; the second is the next
step.

Counts hold: PASS 1,267, DIFF 66, BUILDFAIL 288, REFUSED 6,315.
