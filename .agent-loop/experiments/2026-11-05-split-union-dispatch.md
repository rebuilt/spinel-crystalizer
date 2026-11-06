# `split` on a union receiver dispatches at run time (iteration 757, 2026-11-05)

## Item

The union-member frontier, first bounded slice: the `split` union arm
(`test_split_nil_poly_receiver`) plus the empty-separator rule it exposed.

## Measurement

`v = pick(true); p v.split(nil)` emitted a raw `.split` on `(Int64 | String)`
because the analyzer types `v` String while Crystal infers the method's union.
The existing arm refused the union with a NAMED REFUSAL; the test wants Ruby's
runtime dispatch (String splits, Integer raises NoMethodError, which never
happens in the program).

## Change

- The named refusal is replaced by a runtime `case` over the receiver: `String`
  and `SpStr` arms call `sp_ruby_split` (the same Ruby-faithful helper the typed
  arm uses), anything else raises a named NoMethodError. The receiver,
  separator and limit are bound to temps BEFORE the dispatch, in Ruby's
  evaluation order; the separator lambda `((counter += 1; sep))` is peeled to
  its tail for the nil/String test.
- A length/size arm for the same shape (`cr_len_recv_pickish`: a local bound to
  a bare method whose tail `if` answers String and a scalar) inlines a
  `case`-of-`sp_len_any`, else NoMethodError — the `v.length > 100` test.
- `sp_ruby_split` learned Ruby's EMPTY-separator rule (chars; a trailing empty
  field for a negative limit or a positive limit past the character count;
  `limit == 1` is the whole string). Caught while validating: the first version
  used a local named `out`, which is a Crystal keyword (`out` parameters), and
  the whole prelude failed to parse.
- Measured first with a broad `cr_split_recv_unionish` gate on the length/size
  arm: 48 changed programs with 11 PASS→DIFF regressions (it preempted the
  emitter's specific size arms); the narrow pickish gate left exactly the
  intended programs.

## Result

- `test_split_nil_poly_receiver` BUILDFAIL→**PASS**
- `test_string_split_empty_separator_limit` REFUSED→**PASS**
- three REFUSED→BUILDFAIL exposures (`boxed_split_regexp_limit`,
  `paren_arg_fresh_element_shared`,
  `share_strings_boxed_fresh_array_element_arg`)

Validated over all 170 corpus programs whose source mentions `.split`: the 33
baselined PASSes held and only the two gains/exposures moved. The manifest
changes for every emitted program (1,950) because `sp_ruby_split` lives in the
unconditional prelude; correctness was validated on the 170 split users plus
the 48-program union set (no PASS regression). Gate green (manifest PASS,
inventory PASS at 32 rows, ledger agree=108 refuse=19 diverge=2). Counts at
HEAD expected: **PASS 1,665 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 251 / REFUSED
7,209**.
