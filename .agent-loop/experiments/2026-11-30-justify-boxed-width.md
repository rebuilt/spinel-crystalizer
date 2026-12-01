# Phase n151 — a BOXED width for the Ruby justify family (`ljust`/`rjust`/`center`)

## Hypothesis

`test/issue_3169.rb` was measured complete at iteration 7 (n150): the emitted
`w = sp_arr_max(counts.keys())` is an `SpValue` (the analyzer types it
`TY_INT`), and the five `sp_*_s(recv, w, pad)` calls have no overload taking an
`SpValue` width, so Crystal cannot type-check the call. Hand-patching the width
to `w.raw.as(Int64)` made the program byte-identical to `test/issue_3169.rb.expected`
(measured at n150). So the fix is the helper overload set: one conversion
helper implementing Ruby's `to_int` plus a generic `w : SpValue` overload per
pad method (the pad block is gated by `uses_str_pad`).

## CRuby conversion probe (`/tmp/jprobe.rb`, `/tmp/jprobe2.rb`, CRuby 4.0.9)

```
float5.9: "ab   "        # 5.9 truncates to 5
float5.0: "ab   "
nil: TypeError: no implicit conversion from nil to integer
str: TypeError: no implicit conversion of String into Integer
nan: RangeError: float NaN out of range of integer
inf: RangeError: float Inf out of range of integer
ninf: RangeError: float -Inf out of range of integer
float-neg: "ab"          # -3.7 truncates to -3, already wide enough
center-nil: TypeError: no implicit conversion from nil to integer
rjust-str: TypeError: no implicit conversion of String into Integer
rat: "ab "               # Rational(7,2) -> 3
true: TypeError: no implicit conversion of true into Integer
false: TypeError: no implicit conversion of false into Integer
sym: TypeError: no implicit conversion of Symbol into Integer
ary: TypeError: no implicit conversion of Array into Integer
hsh: TypeError: no implicit conversion of Hash into Integer
to_int7: "ab     "       # a user object WITH to_int converts (7)
to_i6: TypeError: no implicit conversion of Object into Integer
plain: TypeError: no implicit conversion of Object into Integer
```

So: nil has its own "from nil to integer" text; Bool is named by VALUE; the
remaining kinds by class name. An object defining `to_int` is not modelled
(the width claim is `TY_INT`, so a user object cannot reach the arm); a user
object without it answers its class name, which the helper does.

## Crystal probe (`/tmp/cprobe/p.cr`)

- `class TypeError < Exception` / `class RangeError < Exception` declared twice
  in one program compiles (reopening with the same superclass is accepted), so
  the pad block can declare them even when another gated block already did.
- `def sp_to_int_arg(v : SpValue) : Int64` with `case v.raw` arms
  `Int -> to_i64`, `Float -> nan?/infinite? checks then to_i64`, `Nil`, `Bool`,
  `else -> sp_ruby_class_name` produced all five probed messages exactly, and
  `sp_ljust_s(s, sp_to_int_arg(w), pad)` answered the padded string for
  `5_i64` and `5.9`.
- `sp_ruby_class_name` is in the UNCONDITIONAL prelude, so the else arm needs no
  new gate.

## Patch (src/codegen_crystal.c, pad block at ~59790)

Add to the `uses_str_pad` block: `class TypeError < Exception`,
`class RangeError < Exception`, `sp_to_int_arg`, and one generic overload per
method:

```
def sp_ljust_s(s, w : SpValue, pad : String) : String
  sp_ljust_s(s, sp_to_int_arg(w), pad)
end
```

A GENERIC receiver is enough: the overload only matches when no other width
type matches, and it re-dispatches through the existing String/SpStr/SpValue/
catch-all set, so a non-String receiver keeps the existing NoMethodError. The
strxr block (only set beside `uses_str_pad`) gains the twin for
`sp_strxr_center`.

## Measurement

- `spinel --target crystal test/issue_3169.rb` + `crystal build --release` + run:
  byte-identical to `test/issue_3169.rb.expected` AND to live CRuby 4.0.9.
- `crystal_emission_manifest.sh check` delta: exactly SEVEN CHANGED programs
  (`test_features`, `test_bundle_string_a`, `test_string_embedded_nul_transform`,
  `test_boxed_transform_poly_answer`, `test_issue_3222`, `test_step_prelude_order`,
  `test_issue_3169`) — the pad/strxr users, not all 9,159.
- Targeted subset of those 7 (`crystal_corpus.sh`, 4 jobs): **6 PASS / 1
  BUILDFAIL** — `test_issue_3169` REFUSED→PASS and every other status held
  (`test_step_prelude_order` keeps its recorded `sp_store_any` Nil-receiver
  BUILDFAIL).
- `crystal_agent_gate.sh`: **GATE: green**, `agree=147 refuse=16 diverge=0`
  (the new `string_justify_boxed_width` ledger case included), manifest and
  inventory ok.
