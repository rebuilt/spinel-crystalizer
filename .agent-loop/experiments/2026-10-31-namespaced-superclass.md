# Iteration 396: a namespaced superclass is carried into the header (+2 PASS)

## Hypothesis

`class Fair < Jobs::Queue; end` emitted a bare `class Fair` (no parent) and
synthesized its own `initialize` with `@items = nil`, so `f.push` was
`undefined method 'push' for Fair`. `cr_emitted_parent` declined any parent whose
nesting differs from the child's, because the header used the bare name — but
the header now spells the parent through the emitted (flattened, module-scoped)
name, which IS resolvable: `class Fair < Jobs::Jobs__Queue`.

## Experiments

1. Relaxing the nesting guard alone gives `class Fair < Jobs__Queue`, which is
   undefined at the top level: the class is emitted INSIDE `module Jobs` under
   its flattened name, so the qualification must include the module.
2. Spelling the parent through `cr_emitted_class_name` (the chain walk the type
   position already uses) yields `class Fair < Jobs::Jobs__Queue`; the program
   then builds and is byte-identical to CRuby (the whole file: the namespaced
   Queue/Urgent/Range, Fair, Money < Numeric, Struct-based Sum, an exception
   subclass and `Late`).

## Result

Manifest delta is 12 programs; a targeted run over exactly those shows:

- `test_subclass_namespaced_builtin_name` BUILDFAIL→**PASS**
- `test_super_qualified_superclass` REFUSED→**PASS**
- three REFUSED→BUILDFAIL (`test_nested_class_inherits_outer_same_name`,
  `test_subclass_ctor_local_beside_path_new`, `test_superclass_self_in_class_body`)
  — programs whose refusal had hidden a downstream gap (same-name nesting,
  a ctor parameter box, a `superclass` on a nested class), now exposed
- no PASS regression, no new DIFF

The REFUSED→BUILDFAIL conversions follow the loop's precedent (iterations 309,
317 landed the same trade): the two PASSes are real, and the three exposed gaps
are named here as the next work items.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

A cross-nesting superclass is carried by its emitted, module-qualified name.

Expected at HEAD: PASS 1,267, DIFF 66, BUILDFAIL 288, REFUSED 6,315.
