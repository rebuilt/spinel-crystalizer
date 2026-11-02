# 2026-11-02 — a user class named `Channel` under the `Sp_` spelling (+3 PASS)

Iteration 505. Frontier item (4): the stdlib-collision rename landed at
iteration 292 only for `Value`/`Box`. Iteration 495 measured that widening it
needs the CONSTRUCTOR site too; this attempt found the remaining sites and
landed the one name the corpus exercises.

## The sites (all four needed)

A user class named `Channel` cannot be opened in Crystal (`Channel(T)` is a
generic). The declaration already went through `cr_class_type_name`, but three
other spellings emitted the bare Ruby name:

1. `cr_emitted_class_name` (the per-class `sp_box`/`sp_box_send` helpers) had its
   own hardcoded `Value`/`Box` test — now a shared `cr_sp_renamed_leaf`
   predicate, applied to the class's own leaf;
2. the const path's parent segment and leaf (`cr_emit_const_path`);
3. **the constructor receiver**: `c = Channel.new` reached the constant read
   through `cr_emit_expr`, whose `NK_ConstantReadNode` case emits the name before
   the const-path tail; a renamed user-class constant is now spelled by
   `cr_class_type_name` at the top of that case.

## Result

`test_rows_value_dropped_begin`, `..._case` and `..._elsif` REFUSED→**PASS**
(byte-identical). Manifest delta is 4 programs: the three gains plus
`test_module_function_namespace`, whose emission changed and which still passes.
The 11-program subset (every program declaring `class Channel`/`class Slice`) is
3 PASS / 8 REFUSED, all baseline statuses.

Measured and NOT included: renaming `Slice` as well gave 3 PASS but one
REFUSED→BUILDFAIL (`test_poly_dispatch_struct_arg_arm`, whose widened element
union `Sp_Slice | Tag` needs a boxed `[]?` dispatch), so the rename list is
limited to the names measured end to end (`Value`, `Box`, `Channel`) and the rest
of Crystal's stdlib generics keep the class-site refusal.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
those 4 rows, DIFF inventory unchanged, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,452**, DIFF **90**, BUILDFAIL **316**, REFUSED
**7,299**.
