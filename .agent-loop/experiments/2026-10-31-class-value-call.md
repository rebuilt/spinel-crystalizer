# A call on a class value is refused by name (iteration 346)

## Finding

`AddTest.select()` and `Point.allocate` have no Crystal form: a class is a
TYPE, not a value, so the emitted call fails with "undefined method 'select' for
AddTest.class". Ruby answers the program's own class method (or
Class#allocate).

## Change

A refusal arm at the END of `cr_emit_call_special` (so every specific remap —
`new`, `===`, `name`, the ordering operators — runs first): when the receiver is
a ConstantReadNode naming a user class and neither the class nor its emitted
ancestors define a CLASS method of that name, name the shape ("a call on a class
value ('X.y'): Crystal has no class objects").

Two refinements were measured and are required:
- a MODULE constant keeps its own path (`Mod === x` and the mixin tests are the
  `===` arm's; without this the arm refused `test_module_case_eq_mixin`, a
  baselined PASS);
- a STRUCT's class surface (`S.members`, `S.keyword_init?`) is SYNTHESIZED, not
  a DefNode scope, so structs are excluded (without this the difference
  ledger's `struct_full` case was refused).

## Result

Manifest delta is 6 programs, all BUILDFAIL→**REFUSED**:
`test_array_subclass_long_local_name`, `test_class_allocate`,
`test_hash_subclass_class_new_block`, `test_hash_subclass_store`,
`test_issue_2953`, `test_poly_dispatch_out_of_line_array_subclass`. No
baselined PASS regressed, no new DIFF. BUILDFAIL 322→316, REFUSED 6,306→6,312.
Expected at HEAD: **PASS 1,243**, DIFF 66, BUILDFAIL 316, REFUSED 6,312.
