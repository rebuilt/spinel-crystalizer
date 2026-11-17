# Array/hash-element `<<` over an immutable String element (n4h)

Item: iteration 14 of the 2026-11-17 run, the frontier's largest refusal family
(`method '<<' is not available on this receiver`, 97 refusals). Iteration 13
landed the global-slot slice (`$g << x`). This turn measured the
**array-element** slice named in the handoff.

## Hypothesis

For `a[0] << "!"` where `a` is already emitted `Array(SpStr)`, the element read
is the shared mutable handle, so the append should run on it. The refusal came
from `cr_missing_method`'s `TY_STRING <<` row, i.e. the analyzer types the read
`String` while the array holds SpStr.

## Measurement

`test/string_self_reader_push` at HEAD refused at line 9 (`a[0] << "!"`).
Emitting a sibling without the shovel showed the declaration is already
`a : Array(SpStr) = [] of SpStr` and the read `a[0_i64]?`; hand-patching the
emitted `.cr` line to `sp_str_shovel(a[0_i64], "!")` built and printed exactly
CRuby's answer (`"n!"`). So the element carrier was right and only the mutator
receiver predicate was missing.

Emitting the other seven named programs after the first arm showed the family is
**not** one seam:

| program | first obstacle after the element arm |
| --- | --- |
| `string_self_reader_push`, `string_array_reader_value` | none (PASS) |
| `strh_array_returned_{implicit_begin,parens_body,rescue,return_sequence}`, `string_callee_reader_store` | callee parameter emitted `Array(String)` |
| `strh_array_returned_return_parens` | same, then `b = []` pinned boxed |
| `dispatched_yield_element`, `route_object_ivar`, `route_dispatch_instance_exec`, `array_concat_capture_identity` | unchanged: the array is a METHOD answer / a mixed literal / a global, so no `Array(SpStr)` declaration exists to hang the element on |
| `string_handle_iter_elements` | unchanged: the refusal is `"t".tap { |x| x << "!" }`, a String LITERAL receiver (mutable in the oracle), not an element |

The parameter half had a measured cause: `cr_scan_spstr_array_params` used the
EMISSION-ORDER predicate `cr_value_is_spstr`, which cannot answer for a bare
`attr_reader` call before the class body is emitted, while the caller's
declaration (emitted after the class) could. Both sides therefore disagreed.
The fix is the pre-pass spelling (`cr_scan_is_spstr` plus a bare-reader arm that
resolves the enclosing class's reader list).

`strh_array_returned_return_parens`'s second method needed one more piece:
`b = []` is handed to a callee whose parameter is `Array(SpStr)`, so the
caller's literal must be that carrier (the same rule as the boxed direction,
which already pinned the poly carrier).

## Change

- `cr_recv_is_spstr_elem`: an index read `x[i]` of an `Array(SpStr)` (tracked
  local, ivar, or a parameter the scan spells `Array(SpStr)`).
- `cr_emit_call_special` claims `<<` on that receiver and emits
  `sp_elem_shovel(<nil-tolerant read>, <Ruby's append arg>)`, a gated helper that
  raises Ruby's `NoMethodError: undefined method '<<' for nil` for an
  out-of-range nil element (Crystal's `[]` would raise IndexError).
- `cr_recv_is_spstr_array` also answers for an `Array(SpStr)` parameter read, so
  a push through the parameter wraps.
- `cr_scan_spstr_array_params` asks the pre-pass predicate, and
  `cr_scan_is_spstr_d` resolves a bare reader call through the enclosing class's
  reader list.
- `cr_scan_pin_flow` marks a local bound to a bare empty literal that is handed
  to an `Array(SpStr)` parameter, and the declaration spells it
  `Array(SpStr).new` before the boxed pin can claim it.

## Result

Manifest delta is EXACTLY the eight programs above (0 changed hashes among the
2,183 previously emitted). All eight PASS byte-identically through
`scripts/crystal_corpus.sh`; the difference ledger and the rejection test stay
green.

HEAD after the step: PASS 2,050 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 107 /
REFUSED 6,968.

## Still refused, measured

`dispatched_yield_element` (array is a method answer), `route_object_ivar` and
`route_dispatch_instance_exec` (mixed-literal arrays), `array_concat_capture_identity`
(global array of SpStr), `string_handle_iter_elements` (String-literal receiver).
Those are the remaining shapes of the family and each needs its own carrier
decision (method-answer pin, mixed-literal element pin, global array slot), not
another element-arm widening.
