# 2026-11-23 — iteration 32: Ruby's ZeroDivisionError for integer `/`/`%`, and Ruby's NoMethodError for a nil element at an arithmetic operand (LANDED, +1 PASS)

## Hypothesis (carried from iteration 31)

`test/int_elem_operand_order` is refused today by the named gap-store refusal
("an Array store past the end … whose reads cannot carry the nil Ruby pads the
gap with"), because its six reads `a[i] OP x` are not admissible uses. Iteration
31's hand-patch reached CRuby on 5 of its 6 lines with the pair

1. an arithmetic operator whose receiver is a gap-widened element read emitted as
   `sp_nilint_op(<read>?, <operand>, "op")` — Ruby's `NoMethodError: undefined
   method '+' for nil`, with Crystal's left-to-right argument order giving
   Ruby's "the operand raises first",
2. Ruby's `ZeroDivisionError: divided by 0` for an integer `/`/`%` at a zero
   divisor (Crystal's own text is `Division by 0`),

so both were landed together: piece 1 alone leaves the program DIFF, which the
honesty rule will not take.

## Probes (Crystal 1.19.1, `/tmp/opencode/it32/probe.cr`, `probe2.cr`)

* Crystal's `//` and `%` already follow Ruby's FLOOR rule — `-7 // 3` is `-3`,
  `-7 % 3` is `2`, `-7 % -3` is `-1`, `-7 // -3` is `2` — i.e. the values need no
  change, only the message.
* `DivisionByZeroError.new("divided by 0")` is accepted, and the emitter's
  exception-name shim already renders the class as `ZeroDivisionError`
  (`cr_crystal_exception_name` maps Ruby's name to Crystal's and back).
* An UNRESTRICTED def (`def sp_int_div(a, b)` — no parameter annotations) is
  instantiated per call signature: `Int64/Int64 → Int64`, `Int32/Int32 → Int32`,
  and it works in a hash literal, an array literal, `.to_s` and with a nilable
  argument. That is why the helper beats an inline ternary, which would union
  the raise's type into the expression.

## What landed (`src/codegen_crystal.c`)

* Prelude: gated `sp_int_div` / `sp_int_mod` (raise `DivisionByZeroError` with
  Ruby's text, then the native `//` / `%`). `sp_nilint_op`'s `/` and `%` arms now
  DELEGATE to them, so the nil test happens before the zero-divisor check, which
  is Ruby's order.
* `cr_emit_binop_call`, before the `//` selection:
  * piece 2 — `cr_nilint_op_name(name)` (`+ - * / % &`) and the receiver is a
    `cr_read_is_gap_elem` and the peer is Integer: emit
    `sp_nilint_op(<recv>?, <peer>, "op")`, the receiver with `nil_ok` set so the
    `[]` read takes `[]?`. Placed BEFORE piece 1 on purpose: `a[1] / z` must
    answer NoMethodError (the nil receiver), not ZeroDivisionError.
  * piece 1 — `/` or `%`, both operands Integer (the analyzer's kind, or the
    two-level literal read `cr_nested_lit_read_is_int`), the name not a
    program-defined method, and the divisor not an integer literal known to be
    non-zero → `sp_int_div(a, b)` / `sp_int_mod(a, b)`.
* `cr_gap_read_ok` admits the new consumption form —
  `cr_read_is_gap_elem(g, read) && cr_nilint_operand_call(g, par, read)` — which
  is what makes the gap widening fire. Because the read walk runs INSIDE
  `cr_scan_gap_arrays`, before the `gap_arrays` pin exists, the receiver question
  is asked of `cr_recv_gap_candidate` (one write, an array-literal value, a
  literal-or-computed store past that length) as well as of `cr_recv_gap_array`.
* Prelude bookkeeping the two gates need: `uses_nilint_op` also emits
  `sp_int_div`/`sp_int_mod` (its body names both) and declares Ruby's
  `NoMethodError` and `TypeError` (Crystal defines neither).

## Measurement

* `bin/spinel --target crystal test/int_elem_operand_order.rb` emits and the
  release build is **byte-identical to CRuby on all six lines** (REFUSED→PASS).
* Emission manifest delta is **13 rows out of 9,159** — the new target plus
  12 programs piece 1 moved
  (`block_tail_rescue_modifier`, `error_protocol_edges`,
  `generator_element_cycle`, `inline_nested_yield_ivar_self`,
  `int_div_mod_pow2_const`, `multi_return`, `narrowed_element_local_pin`,
  `nested_while_shared_header`, `nil_free_method_version`,
  `percent_literal_command_arg_heredoc_text`,
  `respond_to_exception_own_class`, `share_strings_borrow`).
  No program left the emitted set and none entered it besides the target.
* All 13 re-run through the corpus harness: **13 PASS** — the 12 baselined
  PASSes held, the target gained.
* The gap/String-handle canary set (18 programs: `user_eq_on_nil_slot`,
  `or_default_never_nil`, `nil_narrowing_flag_window`, `iter_bound_evaluated_once`,
  `array_pad_through_sequence_receiver`, `hoisted_store_clears_nil_bit`,
  `nested_while_shared_header`, `array_nil_bit_after_shift_and_backtrack`,
  `array_literal_range_past_end`, `empty_array_index_store_object`,
  `int_array_array`, `string_index_write_boxed`,
  `handle_shape_r11_poly_mutate_alloc_arg`, `setbyte_handle_in_place`,
  `embedded_nul_promoted_handle`, `string_enum_arg_forms`,
  `nil_free_method_version`, `array_fill_offset_check`): **17 PASS**, the single
  BUILDFAIL `test_embedded_nul_promoted_handle` being its BASELINE status (the
  parked `Packed` rename), not a move.
* Full gate green: agree=131 refuse=17 diverge=0, manifest ok for 9,159,
  inventory 27 rows.

## Traps found and fixed while measuring

1. The first 13-program run put `test_nested_while_shared_header` and
   `test_nil_free_method_version` (both baselined PASS) into BUILDFAIL:
   `undefined method 'sp_int_div' for top-level` — `sp_nilint_op`'s body names
   both helpers, so emitting it must emit them (fixed in the prelude condition,
   not at the call sites, so no program can set one flag without the other).
2. `sp_nilint_op` raises Ruby's `NoMethodError` and `TypeError`, classes Crystal
   1.21 does not define; a program that only uses the helper needs the same
   declarations every raise site gets. `uses_nilint_op` now sets
   `rb_exc_no_method`/`rb_exc_type` (the existing block still suppresses them for
   a program class of the same name).
3. `cr_recv_gap_array` cannot answer inside the scan (the pin is what the scan is
   about to set) — the read walk needs the CANDIDATE question, not the pinned one.

## Residual (not this item)

* Piece 1 deliberately leaves `/` and `%` on a Float, poly or boxed receiver on
  their existing paths, so only integer pairs answer through the helpers.
* A divisor literal known to be non-zero (`x / 2`) keeps the inline operator, so
  the arm's blast radius stays at 12 programs.
* `test_loop_bounded_index_read` (DIFF, `nil-extension`) still stops at
  `late[r]`: a read of a receiver the gap model does not widen.
