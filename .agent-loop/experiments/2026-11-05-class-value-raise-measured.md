# Class-value `raise` and rescue-variable dispatch measured and reverted
(iteration 743, 2026-11-05)

## Item

STATE frontier #1, the class-value surface
(`test_raise_class_value_user_method`, `test_poly_set_backtrace`,
`string_handle_initialize_arms`).

## What was built (and thrown away)

Two pieces were implemented and measured over their affected programs:

1. **`raise <class-value>, msg` / `raise <class-value>`** where the class is a
   runtime value: an if-chain comparing the metaclass (`if __k == Klass`) with
   one arm per program exception subclass (`class_is_exc_subclass`), calling
   `Klass.new(msg)` / `Klass.new`, else Ruby's `TypeError` ("exception
   class/object expected").
2. **A user method on the rescue variable**: an `is_a?` chain over the program
   exception classes that define the method, with `NoMethodError` otherwise
   (the `e.label` seam of the target).

## Measurement

- Piece 1 alone: manifest delta 3 programs; `rescue_arms_share_a_name`
  **PASS→BUILDFAIL** (its re-raised class value took the per-class chain), and
  `test_raise_class_value_user_method` still did not build (`e.label`).
- Pieces 1+2: manifest delta 23 programs and **7 baselined PASS regressions**
  (`call_plan_renderer_result`, `exception_message_nul`,
  `exception_nonstring_message_typed`, `exception_subclass_ivar`,
  `exception_subclass_ivar_reraise`, `exception_subclass_result_slot`,
  `exception_super_interpolated_message`, `exception_super_message`,
  `raise_user_subclass`, `rescue_arms_share_a_name`,
  `rescue_namespaced_exception`, `rescue_var_subclass_method`); the
  `is_a?`/`as` chain changes builtin exception-method dispatch and rendering
  (`message`, `to_s`, `inspect`, `backtrace`) that the existing arms already
  answer.

Both were reverted; the tree is at the iteration-741 HEAD.

## Conclusion / unblock for the next attempt

`raise` on a class value is not a standalone rung: it needs the class-VALUE
model (`SpClassName` is the emitted representation for a stored class value —
`test_poly_set_backtrace` now fails at `SpClassName#new`) together with a
rescue-variable dispatch that defers to every existing builtin-exception arm
(`message`/`to_s`/`inspect`/`backtrace`/`class`) and only claims a method no
builtin class in the hierarchy answers. `string_handle_initialize_arms` also
needs a runtime `.new` over a class-value ARRAY (`ks[i].new(t)` must accept the
String|SpStr argument in every constructor arm). Gate green (`--fast`) after
the revert.
