# 2026-11-02 — `super` in a user exception's `initialize` (+9 PASS, 5 exposures)

Iteration 510. Frontier: the `super` bucket (20 sole-obstacle programs, "a `super`
in a class whose superclass has no superclass").

## Measurement

`cr_super_ok` refused every `super` in a class whose Ruby parent is a BUILTIN,
because `cr_emitted_parent` answers only for user parents. An EXCEPTION class is
different: `cr_exception_superclass` gives it a Crystal superclass anyway
(`class MyError < Exception`), so `super("boom")` resolves against Exception's
message constructor. Probed on the corpus exception programs: they build and
match CRuby.

## Change (three pieces)

1. `super(...)`/bare `super` in an exception class's `initialize` (arity ≤ 2) is
   allowed when `cr_exception_superclass` is non-NULL.
2. Two guards, both MEASURED: the class must not call `super` from another method
   and must not override `message`/`to_s`/`inspect`/`==`/`!=` — those programs
   diverged (`exception_message_override`: Ruby's Exception#to_s/#message consult
   the DYNAMIC override; `gc_fresh_receiver_eq_exc_rooted`: the same for #==), and
   Ruby's `?`-free default rendering is what the emitted parent answers.
3. A bare `raise SomeClass` whose Crystal spelling is a DIFFERENT class
   (`StandardError` rides `Exception`) now passes the RUBY class name as the
   message — Ruby's answer for `raise StandardError` is `"StandardError"`, and the
   old spelling rendered `"Exception"` (measured on
   `test_exception_super_message`).

## Result

Manifest delta is 14 programs, all REFUSED at the baseline: **9 REFUSED→PASS**
(`exception_subclass_ivar`, `exception_subclass_ivar_reraise`,
`exception_subclass_p_inspect`, `exception_subclass_raise_2arg`,
`exception_super_interpolated_message`, `exception_super_message`,
`ivar_array_slot_inherited`, `namespaced_exception_boxed_method`,
`rescue_var_subclass_method`), 5 REFUSED→BUILDFAIL exposures
(`exception_message_nul`, `exception_subclass_result_slot`,
`rescue_arms_share_a_name`, `rescue_module_bare_reader`,
`string_handle_initialize_arms`), and **0 DIFF**. The 2 DIFF-avoiders above stay
REFUSED, as do `cls_fact_super_builtin_answers_self` and `super_arg_handle_pull`.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
those 14 rows, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Expected at HEAD: **PASS 1,464**, DIFF **88** (2 rows owed), BUILDFAIL **320**,
REFUSED **7,285**.
