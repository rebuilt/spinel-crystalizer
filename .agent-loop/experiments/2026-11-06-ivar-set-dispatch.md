# `instance_variable_set` over a class's declared ivars (5 gains)

(iteration 785, 2026-11-06)

## Item

The boxed/union `instance_variable_set` cluster:
`test_boxed_receiver_aliases` (`undefined method 'instance_variable_set'`),
plus the `computed_ivar_get_*`/`ivar_set_*`/`poly_ivar_fetch_block` siblings.

## Measurement

Crystal's ivars are static and private, so a dynamic write needs (a) an
already-declared slot, (b) a per-class writer, and (c) the declaration to accept
the assigned kinds. Ruby semantics: a nil assignment makes the slot nil (the
reader then answers nil), and the method returns the value. The alias-cycle
probe also writes `cycle = cycle`, which Crystal rejects ("expression has no
effect") — a Ruby no-op.

## Change

- A pre-scan records every `instance_variable_set(:@x, v)` with a literal
  Symbol name (`g.ivar_set_names`), and marks the matching declared ivar
  nilable when the value is a nil literal; the declaration consults that set.
- Every emitted non-Struct class with such a declared ivar gets
  `def sp_ivar_set(name : Symbol, val : SpValue) : SpValue`, a case over the
  ivar names unboxing `val` to the slot's type (`sp_unbox_i/f/s/b/sym`, or
  `sp_unbox_as` for user objects; a nilable slot takes
  `(val.raw.nil? ? nil : …)`), answering `val`.
- Top-level free overloads `sp_ivar_set(v : <Class>, name, val)` call the
  writer; a generic overload raises Ruby's NoMethodError for other kinds.
- The call site emits `sp_ivar_set(recv, sym, sp_box(value))` for a
  two-argument call with a literal Symbol and a receiver that may be a USER
  OBJECT (`ty_is_object`/POLY/UNKNOWN) — a definite String/SpStr/container
  receiver keeps its previous refusal (the C backend's per-handle ivar table is
  not modelled here; `test_builtin_value_ivar_set` was measured to become a
  DIFF without this gate).
- `x = x` on an already-bound local is emitted as a no-op (Ruby's self
  assignment; Crystal rejects it).

## Result

Manifest delta 12 programs, all re-run: **5 gains** —
`test_boxed_receiver_aliases` (BUILDFAIL→PASS),
`test_poly_ivar_fetch_block` (BUILDFAIL→PASS),
`test_instance_variable_set_value_class`,
`test_issue_3227_reflection_reads`,
`test_ivar_set_literal_nil_and_poly` (REFUSED→PASS) — plus two recorded
REFUSED→BUILDFAIL exposures (`test_array_push_stmt_ivar_set_by_name`,
`test_ivar_set_shared_string_slot`); the rest held. No PASS regression, no new
DIFF. Gate green (`JOBS=12`; manifest PASS, inventory PASS at 32 rows, ledger
agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,701 / DIFF 32
/ EXITDIFF 2 / BUILDFAIL 223 / REFUSED 7,196**.
