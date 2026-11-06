# A fresh literal's unshift of a foreign value, and Comparable's respond_to?
(iteration 745, 2026-11-05)

## Item

The first `respond_to?` exposure: `test_array_empty_and_pattern`.

## Measurement

After iteration 744's fold the program built further and stopped at
`Array(Int64)#unshift` given `nil` —
`p [1, 2].unshift(nil)`, `p [1, 2].unshift(nil, nil)`, plus a Float twin.
Ruby widens the array; the emitter's push-lift only covered `<<`/`push`/
`append`, and the `sp_store_any` path cannot express insertion at the FRONT.

The program also checks `Ver.new(5).respond_to?(:<)` / `:between?` on a class
that `include Comparable` and defines `<=>`; the new fold answered false
because Comparable's operator surface is not in the class's own method table.

## Change

1. A fresh non-empty array literal whose element type cannot hold an
   `unshift`/`prepend` argument is spelled as the boxed carrier and inserted
   natively: `([sp_box(e0), …] of SpValue).unshift(<boxed args>)` (Ruby's
   left-to-right element evaluation preserved).
2. `cr_class_answers_method` answers the Comparable surface (`<`, `<=`, `>`,
   `>=`, `==`, `between?`, `clamp`) when the class has a `<=>` and its body (in
   any reopening) has `include Comparable` — `cr_class_includes_comparable`
   walks the class bodies for that include.

## Result

Manifest delta 2 programs; `test_array_empty_and_pattern` REFUSED→**PASS**,
byte-identical to CRuby (all 20 lines: Comparable predicates, empty-literal
operands, `unshift nil`, Float include?, `nil?`/`empty?`), and
`test_concat_value_unheld_receiver` kept its BUILDFAIL. No PASS regression, no
new DIFF. Gate green (manifest PASS, inventory PASS at 32 rows with the stale
`display` row, ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected:
**PASS 1,651 / DIFF 31 / EXITDIFF 2 / BUILDFAIL 264 / REFUSED 7,211**.
