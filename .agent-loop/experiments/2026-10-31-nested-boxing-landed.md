# Iteration 399: the three-piece nested-class boxing rung lands (+1 PASS)

## Hypothesis

Iterations 397–398 measured that `test/subclass_ctor_local_beside_path_new`
needs three coordinated pieces. This iteration lands all three.

## Pieces (each measured separately first)

1. **Top-level `sp_box` overloads for nested classes.** A namespaced class is
   emitted INSIDE its module, where a body `def` is a module instance method, so
   the overload is emitted in a post-pass after Pass 1 at the top level, named
   through `cr_emitted_class_name` (`N::Doc`). A constant-segment validity check
   skips stdlib-mangled names (`_Foo__Mutex`), which otherwise regressed
   `test_class_named_like_native_class` PASS→BUILDFAIL.
2. **`cr_node_is_spvalue` on the `.class` boxed arm**, so a value the analysis
   knows is an `SpValue` reads through `sp_class_of_boxed`.
3. **Inherited-getter scope resolution for `returns_boxed`**: the marking for
   `N::Frag#d` is stored under that scope, and `cr_callee_scope` for `f.d` with
   `f : MyFrag` answers the SUBCLASS scope, so the lookup now walks the emitted
   parent chain for a scope on that class answering the name. The endless-def
   tail (`def d = @d`, no StatementsNode) is read through `cr_tail_stmt`.

## Result

`test/subclass_ctor_local_beside_path_new` is byte-identical to CRuby
(`MyDoc`, `N::Doc`). Manifest delta is 57 programs (the nested-class overloads
touch every program with a nested class); the targeted run gives
`test_subclass_ctor_local_beside_path_new` BUILDFAIL→**PASS** with no PASS
regression and no new DIFF. The two remaining iteration-396 exposures
(`test_nested_class_inherits_outer_same_name`,
`test_superclass_self_in_class_body`) stay BUILDFAIL.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

Nested-class boxing works end to end: the overload at the top level, the boxed
`.class` read, and the inherited-getter marking.

Expected at HEAD: PASS 1,268, DIFF 66, BUILDFAIL 287, REFUSED 6,315.
