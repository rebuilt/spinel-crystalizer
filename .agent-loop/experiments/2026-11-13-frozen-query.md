# frozen? on Strings (iteration 15)

## Hypothesis

The `frozen?` sole-obstacle bucket (15 programs, 17 when non-corpus
`test/analysis-forms/` and `test/share/` files are counted) is mostly a STRING
question: a `-@` result, a `MatchData#string`, a String-keyed Hash key or a
mutable buffer. Ruby 4.0.9 (the corpus oracle) answers `true` for a frozen
String and `false` for the mutable ones, and the emitter can PROVE the answer
from the expression shape without a runtime flag. A guessed `false` is unsafe:
a program that mutates the value would print the wrong text, because this
backend spells Ruby's mutable String as an immutable Crystal String plus the
`SpStr` handle.

## Measurements

Classified the 17 sole-obstacle programs by receiver:

| program | receiver | Ruby's answer | provable shape |
|---|---|---|---|
| `string_conformance_batch` | `"x".-@` | true | `-@` |
| `string_unary_minus_poly` | `(-x)` over a poly slot | true | `-@` |
| `string_conformance_batch6` | `f = -s0` | true | local write |
| `yield_receiver_builtin_method` | `negate_any { "ab" }` | true | callee tail `-@` |
| `yield_receiver_builtin_follows_receiver` | `negated { "ab" }` | true | callee tail `-@` |
| `matchdata_frozen_query` | `m001.string` | true | `MatchData#string` |
| `boxed_matchdata_string` | `m.string` (boxed read) | true | boxed form not nameable |
| `share_strings_hash_transform_params` | `transform_keys { |k| }` | true | Hash key |
| `straight_line_append_accumulator` | `render` (SpStr callee) | false | TY_STRBUF callee |
| `dir_path_copy_identity` | `d.path` | false | needs a fresh copy |
| `class_value_own_name_dispatch` | `k.name` | true/false | Store defines `name` |
| `test_issue_2953` | `C001.frozen?` | - | class value |
| `share/param_chain...`, `share_poly_passthrough_literal`, `dispatch_raise_arms_fallback_param`, `spliced_tail_case_published_call` | expected file generated with `--enable-frozen-string-literal`; the corpus oracle (plain `ruby`) differs on another line | - | not a gain |

Hand-patched emitted `.cr` files byte-identical to CRuby before emitting
anything:

- `sp_neg_any(x)` overloads (`String` identity, `Int`/`Float` negation):
  `string_unary_minus_poly` byte-identical; Crystal dispatches a
  `String | Int64` union across the overloads (probed).
- `sp_byteslice1(s, i)`: `"abc".byte_slice?(3, 1)` is `""` where Ruby's
  `byteslice(3)` is nil. The helper takes Ruby's one-index nil boundary.
  `string_conformance_batch` byte-identical.
- `sp_str_fresh(s)` = `String.build { |io| io << s }` for `Dir#path`: Crystal's
  `String#dup` returns the SAME object (`same?` true, probed), so `equal?` on a
  `Dir#path` cannot be Ruby's false. NOT landed (a Dir identity rung of its own;
  without it `dir_path_copy_identity` keeps its refusal).
- The `SpStr#[]=` VALUE forms (`u[0,2] = v`, `w["bc"] = v`, range index)
  return an IO in Crystal; wrapping them to answer the argument makes
  `string_conformance_batch6` byte-identical. NOT landed (a mutable-String
  store rung of its own).

## Result (landed)

New gated `cr_str_frozen_static` answers `frozen?` only where the shape PROVES
it: a String literal's `fzl` flag, a `freeze` result, `-@`, a typed
`MatchData#string` (Ruby 4.0 freezes the copy), a Hash String/Integer key, and a
`TY_STRBUF`-returning callee with no `freeze` in its body. Every other String
keeps the refusal. Seams the arm exposed and the same turn fixed:

- `-@` on a POLY/UNKNOWN operand (Crystal's unary minus resolves only the
  numeric members) through `sp_neg_any`;
- the one-index `byteslice` nil boundary through `sp_byteslice1`;
- `Integer#magnitude`/`Float#magnitude` is `abs` (a POLY receiver with no
  program method of the name too);
- the scan recognizes a zero-argument `String.new` as the mutable handle, which
  also widens a parameter that receives one
  (`test_subclass_inherited_string_slot` went REFUSED -> PASS).

Corpus transitions over the 340 `frozen?`-mention subset and the full emitted
manifest delta (16 programs, all re-run): **8 REFUSED -> PASS**
(`matchdata_frozen_query`, `share_strings_hash_transform_params`,
`straight_line_append_accumulator`, `string_conformance_batch`,
`string_unary_minus_poly`, `subclass_inherited_string_slot`,
`yield_receiver_builtin_follows_receiver`, `yield_receiver_builtin_method`),
0 PASS regressions, 0 new DIFF. The other 8 changed programs were already PASS
and re-ran PASS.

Conclusion: the rung is landed; `dir_path_copy_identity` and
`string_conformance_batch6` need their own (measured) rungs, and the boxed
`MatchData#string` read needs the boxed-container model.
