# `raise` with a computed class value, and user methods on rescued exceptions

(iteration 793, 2026-11-06)

## Item

`test_raise_class_value_user_method`
(`wrong number of arguments for 'raise'`): `raise k, "one"` / `raise kl, "two"`
/ `raise(kl)` where the class is a runtime value, followed by `e.label` on the
rescued exception.

## Measurement

Two missing pieces, both measured in the emitted program: (1) `raise` with a
computed class value emitted `raise(k, msg)` (Crystal's raise takes one
argument); (2) the rescue binding is `Exception`, so `e.label` — a method only
the program's exception classes define — has no Crystal form. A first cut of the
class-value chain also broke the PASS program `test_rescue_arms_share_a_name`
because `raise x` there re-raises an exception INSTANCE (its own typed
constructor cannot take the String message the chain passed), and because
`Misplaced#initialize(line)` cannot be constructed from a String.

## Change

- `raise <class value>[, msg]` (the value typed TY_CLASS/POLY/UNKNOWN) emits a
  `begin` binding the class (and message) once, then a per-class chain: for the
  NO-MESSAGE form a leading `is_a?(Exception)` arm re-raises the instance; the
  native Crystal exceptions construct directly; user exception classes are
  included only when they have no own `initialize` (a typed constructor that
  cannot take the message would be a build error; a class value of such a class
  falls to Ruby's TypeError else arm); anything else raises Ruby's
  `TypeError: exception class/object expected`. The no-message form passes the
  class's Ruby name as the message (Ruby's bare `raise Klass` message).
- A zero-argument USER method on a TY_EXCEPTION receiver (a rescue variable)
  emits a per-class `case` over the program's exception classes that define it;
  the else raises Ruby's NoMethodError naming the runtime class. Builtin
  Exception methods (`message`, `backtrace`, `class`, ...) keep their arms.

## Result

Manifest delta 3 programs, all re-run: `test_raise_class_value_user_method`
BUILDFAIL->**PASS**, byte-identical to CRuby
(`"w:one"`, `[GadgetError, "g:two"]`, `[WidgetError, "w:two"]`,
`"g:GadgetError"`); `test_rescue_arms_share_a_name` held PASS (after the
instance and constructor-shape guards); `test_string_handle_initialize_arms`
held BUILDFAIL. No PASS regression, no new DIFF. Gate green (`JOBS=12`;
manifest PASS, inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2).
Counts at HEAD expected: **PASS 1,707 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 221 /
REFUSED 7,197**.
