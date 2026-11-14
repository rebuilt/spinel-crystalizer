# 2026-11-13 — `Data#with` lands (+5 PASS); the exception-clause rung is blocked behind raise-site fidelity

## Part A — the assigned `sp_aref_any` widening: confirmed parked

The handoff's item was to widen the poly index-read dispatch (iteration 906)
to a boxed/poly LOCAL (`test_dup_untyped_index_write_shape`) and to
`cr_call_maybe_boxed_array` (`test_local_read_before_widen`). Both programs are
already PARKED with a written reason:

- `BLOCKERS.md:66` `test_dup_untyped_index_write_shape` — needs the "boxed
  local variable" value model: `h[:missing]` feeds `v` into `v ||= []`, whose
  `SpValue` slot cannot answer `[]`; the fix is a run-time `case` over the
  SpValue union at the `[]`/`[]=` site (the parked boxed-container model).
- `BLOCKERS.md:59` `test_local_read_before_widen` — needs the "union member
  list in the emitter" model (56 sole-obstacle members).

Both still fail `undefined method '[]' for Int64` at HEAD, so widening the
gate without that model only moves the error. The handoff authorized
re-surveying in that case: the BUILDFAIL survey over `20261113-134701` gives
105 build failures with the largest cluster at 2 (every multi-program family
already named) and 97 singletons, and the first-obstacle histogram over the
9,159-program WHYS re-run (2,438 programs with a sole obstacle) is headed by
parked representation rungs — proc/lambda, Rational/Complex, poly/unknown
ivars, pattern matching. Two buckets were NOT parked: the exception-clause
family (157) and `Data#with` (7).

## Part B — the exception-clause rung: ceiling 14, re-confirms the parked row

157 programs refuse ONLY because `rescue NoMethodError`, `TypeError`,
`NameError` or `RangeError` is named (the emitter refuses those operand
classes because their raise sites are not faithful; `rescue ArgumentError`
&co. already emit as `rescue SpNamedError`, and iteration 520 added the
`sp_std_error?` re-raise filter). `BLOCKERS.md` already carries this bucket (the
2026-11-13 iteration-964 row measured 201 such programs at 17 PASS / 42 DIFF /
117 BUILDFAIL / 24 REFUSED / 1 HANG); the handoff listed it as un-parked, so it
was measured again at HEAD, on the 157 whose clause is their ONLY obstacle.

Probe (landed, measured, reverted): those four operand classes emitted as
`rescue SpNamedError | Crystal:: raises` —

    PASS 14   DIFF 34   BUILDFAIL 109   (of 157)

Every one of the 34 DIFFs is a raise site that is already wrong, independent
of the clause: `Array#first(-1)` / `a[-1]` / `fetch(:missing)` answering a
Crystal `IndexError`/`ArgumentError` instead of Ruby's IndexError with Ruby's
text, `Int64` arithmetic wrapping where Ruby grows a Bignum, `(-..1).each`
raising `NoReturn` instead of `StopIteration`, `nil.gcd(2)` and
`[1,2,3].sum(:sym)` raising the wrong class, `e.message`/`e.backtrace`
rendering Crystal's text. Shipping the clause would buy 14 PASS at the cost of
34 new divergence rows in the inventory (33 -> 67) over wrong answers the loop
does not merge, which is exactly what the gate exists to stop. PARKED, with
its unblock: work the `IndexError`/`ArgumentError` raise-site family first,
then re-measure the clause ONE OPERAND CLASS AT A TIME so only classes whose
raise sites are proven faithful join — and only with the `sp_std_error?`
filter kept (a catch-all `rescue` silently disables it).

## Part C — `Data#with`: the rung that landed

Bucket: 7 programs whose only obstacle is `with` on a `Data.define` sequence.
The emitter was worse than refusing: the class body emitted a
`def with(**changes)` body that assigned each member THROUGH the receiver and
answered a new instance — so the receiver kept the new values (Ruby never
touches it) and the empty list answered a copy where Ruby answers the receiver
itself — while the call site refused the name, since a run-time Hash
double-splat cannot type check against a record's keywords, so no program could
ever reach the method.

Ruby (probed): `d.with` IS the receiver (`equal?` holds); `d.with(x: 1)` is a
NEW instance whose named members are replaced and whose other members are
copied; a name outside the member list raises `ArgumentError: unknown
keyword: :zz` (plural `unknown keywords: :a, :b`); the replacement is by
value and a nil is legal.

Crystal 1.21 (probed): `Data` has no `define`; a run-time Hash double-splat
does not type check against a record's keywords (`no overload matches 'new'
with named tuple (NamedTuple(...))`); and a nil cannot reach a non-nilable
member at all. So the Hash cannot be forwarded — the arm must decide from the
LITERAL keyword names, which is also exactly what Ruby's keyword error needs.

Landed:
- **class body** (the `Data.define` block, skipped when the class chain
  defines `with`): two overloads instead of the `**changes` one —
  `def with : X; self; end` and
  `def with(*, name : T = @name, ...) : X; X.new(@name, ...); end`, where each
  parameter DEFAULTS to the receiver's own member (Crystal resolves the
  zero-argument call to the arity-0 overload), typed by the member's slot
  spelling, which is already nilable exactly where the slot may hold nil.
- **call site** `cr_emit_data_with`, hooked before the "not in the Crystal
  subset" allowlist gate: it claims `with` on a `Data.define` class only when
  every argument is a literal keyword or a literal-Hash double-splat whose
  keys are all literal Symbols, declines an override and a `with(&block)`,
  answers the receiver itself for the empty list, emits `recv.with(k: v, ...)`
  for a member list (boxing a value that rides a poly member slot with
  `sp_box`), and raises Ruby's `ArgumentError` inline (after evaluating the
  receiver) when a name is not a member. It declines, leaving the named
  refusal, for a value that may answer nil into a slot that cannot hold one
  (`cr_value_may_nil_arg` / `cr_arg_static_index_miss` on a non-nilable,
  non-SpStr, non-poly member) and for a reserved member name.

Measured honestly, HEAD vs HEAD-with-the-change, over the change's exact
manifest delta (27 programs: 21 re-emitted, 6 newly emitted), both runs with
the same corpus harness:

    REFUSED -> PASS       test_data_with
    REFUSED -> PASS       test_data_with_no_overrides_is_self
    REFUSED -> PASS       test_data_with_unknown_kw
    REFUSED -> PASS       test_data_reopen_reader
    REFUSED -> PASS       test_class_maker_through_send
    REFUSED -> BUILDFAIL  test_data_with_shared_string_member   (exposure)
    21 programs re-emitted, status unchanged;  0 PASS regressions.

(`test_boxed_comparable_builtin_default` DIFF->PASS and
`test_struct_keyword_init_inspect` BUILDFAIL->PASS look like gains when
compared with the newest run, but that run predates iterations 31-35: the
before/after pair above attributes neither to this change.)

Gate green (build, refusal, manifest 2,106 emitted / 9,159, inventory clean,
ledger agree=115 refuse=17 diverge=2 — unchanged). Counts at HEAD:
**PASS 1,963 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 109 / REFUSED 7,053**
(the 1,958 / 32 / 108 / 7,059 projection with these six transitions; the
driver's next full run must confirm).

Residual, recorded and not shipped:
- the exposure: `test_data_with_shared_string_member` now builds and fails at
  `Section.new(name: "x", data: buf)` where `buf = +"abc"` — an SpStr cannot
  be stored in a `String` member slot. That is the parked mutable-String
  VALUE model, and the honest named refusal for it ("a mutable String stored
  in a Data member") is the next item in that family.
- `test_data_reopen_method` and `test_data_with_nil_member` move to `to_h` on
  a reopened Data class; `test_data_with_poly_member_coerce` to the poly-ivar
  declaration. All three stay honest refusals at their real next seam.
- `with(**h)` with a computed keyword list keeps the named refusal — the only
  spelling left for the method.
