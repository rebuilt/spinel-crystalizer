# A literal `if`/ternary predicate folds at emission time (iteration 759,
2026-11-06)

## Item

The union-member frontier's `Hash|Nil#key` candidate (`test_poly_face_nilable_param`)
turned out to be a FOLD problem: every helper is called with
`true ? <hash/array/string> : nil`, and the emitter kept the conditional, so
each callee was specialized on a union.

## Measurement

`(if true { "a" => 1 } else nil end)` was emitted verbatim; Crystal then sees
`Hash(String, Int64) | Nil` and `x.key(1)` has no arm. Folding the literal
predicate makes the argument concrete, so the callee monomorphizes.

## Change

- `cr_emit_if` folds a pure LITERAL predicate (True/False/Nil/Integer/Float/
  String/Symbol; 0 is truthy) through the same folded-if path as the existing
  static size comparisons, with two guards measured on regressions:
  the DISCARDED branch must contain no variable write (`x = "set" if false;
  p x` still declares `x` as nil — dropping the branch broke it), and in a
  VALUE position the taken branch must be a single expression
  (`test_if_expr_multi_stmt_body` lost its value otherwise).
- `cr_emit_if_folded`'s `elsif` recursion called ITSELF with the same node
  (`if false … elsif true …`) — an infinite loop the fold exposed; it now calls
  `cr_emit_if`.
- `Hash#key(value)` on a Hash/poly/unknown receiver goes through the gated
  `sp_hash_key` (first key whose value `==` the argument, nil on a miss).

## Result

Manifest delta 13 programs, all re-ran with 2 gains and no PASS regression, no
new DIFF:

- `test_poly_face_nilable_param` BUILDFAIL→**PASS**
- `test_poly_string_length_chars` BUILDFAIL→**PASS**

(and `test_alias_under_modifier`'s measured HANG from the fold's `elsif`
recursion is gone; the program stays REFUSED for its alias). Gate green
(manifest PASS, inventory PASS at 32 rows, ledger agree=108 refuse=19
diverge=2). Counts at HEAD expected: **PASS 1,668 / DIFF 32 / EXITDIFF 2 /
BUILDFAIL 248 / REFUSED 7,209**.
