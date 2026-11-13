# A two-argument slice on a `String | SpStr` parameter

Iteration 20 (2026-11-13). Item: `test_byref_optional_param`, exposed by
iteration 970's `= nil` optional-parameter rule (REFUSED -> BUILDFAIL).

## Hypothesis

`def show(label, s); puts "#{label} #{s.size} #{s[0, 3].inspect}"; end` is
called only with mutable Strings (`s = String.new; s << "a"`), so
`cr_scan_spstr_params` marks the parameter and the declaration becomes
`s : String | SpStr`. The `[]` emitter's two-argument MUTABLE-String arm gates on
`rt == TY_STRBUF || cr_value_is_spstr(g, recv) || ...`, and neither answers for a
PARAMETER read: `cr_value_is_spstr` consults `spstr_locals` (emission-order
locals), while a parameter is keyed in `spstr_params` (`cr_read_is_spstr_param`).
So the slice falls through to the plain String arm, which appends `?` to a bare
`[]` -- `undefined method '[]?' for SpStr`.

## Measurement

    bin/spinel --target crystal test/byref_optional_param.rb -S > p.cr
    grep -n 'def show' p.cr
    # def show(label : String, s : String | SpStr)
    #   puts("#{label} #{s.size()} #{s[0_i64, 3_i64]?.inspect()}")
    crystal build --release -o p.bin p.cr
    # Error: undefined method '[]?' for SpStr

Confirmed: the receiver is the union `String | SpStr`; the read is under
`nil_ok` (the interpolation sets it, iteration 591), and it fell through the
mut-slice arm.

## Change

1. Add `cr_read_is_spstr_param(g, recv)` to both mut-slice arm gates (the
   `nil_ok` arm in the `[]` case and the non-nil arm in the call emitter).
2. Widen the helper to `s : String | SpStr` (its body already goes through
   `s.to_s`, so a plain String and a mutable SpStr both work) instead of adding a
   second overload.

## Result

See the commit/STATE entry: `test_byref_optional_param` BUILDFAIL->PASS,
manifest delta is the complete changed set, all re-run.
