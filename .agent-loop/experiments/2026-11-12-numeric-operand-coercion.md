# Ruby's numeric operand coercion (measured at iteration 931, NOT landed)

Carried as the next item: the measured patch is described here so the next
iteration can land it directly. It was implemented and verified at iteration
931, then reverted because that turn's assigned item was `File.binwrite` and the
contract is one item per turn.

## The two programs

`test/float_coerce_typeerror` (13 lines) and `test/integer_shift_float_and_coerce`
(13 lines), both BUILDFAIL at this HEAD. Ruby's answers, measured on CRuby 4.0.9:

```
1.5 + nil    -> TypeError: nil can't be coerced into Float
1.5 + "s"    -> TypeError: String can't be coerced into Float
1.5 + :a     -> TypeError: :a can't be coerced into Float
1.5 + true   -> TypeError: true can't be coerced into Float
1.5 + [1]    -> TypeError: Array can't be coerced into Float
1.5 - nil / * nil / / nil -> TypeError
5 % "x"      -> TypeError: String can't be coerced into Integer
5 + "x"      -> TypeError: String can't be coerced into Integer
5 * :sym     -> TypeError: :sym can't be coerced into Integer
5 % [1]      -> TypeError: Array can't be coerced into Integer
5 & 2.0      -> TypeError: 2.0 can't be coerced into Integer   (the VALUE)
5 | 2.0, 5 ^ 1.5 -> the same TypeError
5 << 2.0     -> 20     (to_int: truncated)
5 << 2.9     -> 20
100 >> 1.9   -> 50
5 << -1      -> 2      (a negative count shifts the other way)
5 << 64      -> 92233720368547758080 (Bignum; NOT modelled, not claimed)
5 << nil     -> TypeError: no implicit conversion of nil into Integer  (different text!)
```

Crystal: every one of these is a build error (`Float64#+` has no `Nil`
overload, `Int64#<<` takes only `Int`).

## The measured patch (verified byte-identical, +2 PASS)

1. Static fold in `cr_emit_binop_call`, inside the `cr_is_binop` block and
   before the class-comparison arm: when `cr_is_arith_op(name)` (a new helper:
   `+ - * / % ** & | ^` — NOT the comparisons, `5 == nil` is false) and
   `!cr_user_method_ok(g, name, comp_ntype(recv), 0)` and the receiver kind is
   `TY_INT`/`TY_FLOAT` and the operand kind is not numeric (and not poly,
   unknown or an object), emit
   `raise TypeError.new("<name> can't be coerced into <Float|Integer>")`.
   The name comes from a new `cr_num_foreign_name(g, id, out, n)`: `NK_NilNode`
   → "nil", `NK_TrueNode`/`NK_FalseNode` → "true"/"false", `NK_SymbolNode` →
   ":" + its value, `NK_StringNode` → "String", `NK_ArrayNode` → "Array", and a
   `TY_STRING`/`TY_STRBUF`/array static kind → "String"/"Array"; anything else
   is not claimed (a non-literal Symbol renders by VALUE in Ruby and a Bool
   value renders "true"/"false", neither statically known).
2. A Float operand of `&`/`|`/`^` on an Integer receiver is the same TypeError
   with the VALUE rendered, so that arm emits
   `raise TypeError.new("#{(<operand>).inspect} can't be coerced into Integer")`
   (Crystal's `Float#inspect` matches Ruby's shortest form).
3. A `<<`/`>>` on a statically-Integer receiver with a Float count must go in
   `cr_emit_call_special`, NOT `cr_emit_binop_call`: `<<` is not in
   `cr_is_binop` (it is the shovel spelling) and is emitted by the generic
   method-call path, so the arm is claimed by the receiver's static kind and
   emits `sp_int_shl(x, n)` / `sp_int_shr(x, n)`, appended only when used:
   `k = n.to_i64; k < 0 ? x >> -k : x << k` (and the mirror for `>>`).
4. `class TypeError < Exception` is appended under a new
   `uses_num_coerce_fold` flag (Crystal has none).

Manifest delta over the whole corpus was exactly the two target programs, so no
other program emits either shape; both re-ran byte-identical to CRuby.

Counts at that measurement: **PASS 1,864 / DIFF 33 / EXITDIFF 2 / BUILDFAIL 124
/ REFUSED 7,136** (from 1,862 / 126).
