# 2026-11-26 — an Integer bit operator whose operand may answer nil (phase n115)

## Hypothesis

`test_hash_boxed_with_nullable_user_hash.rb` holds a BUILDFAIL of

    expected argument #1 to 'Int64#^' to be Int32 or UInt64, not (Int32 | UInt64 | Nil)

at `total = total ^ x.hash()`. `x` is the block parameter over the mixed literal
`[1, "a", :b, Tag.new("xy")]`, so `x.hash` is the union of `Int64#hash`
(`Int32`), `String#hash` (`UInt64`), `Symbol#hash` and `Tag#hash` — and
`Tag#hash` is `@name&.size`, whose Crystal type is `Int32 | Nil`. If Ruby's
answer for `Integer#^` with a nil operand is the same TypeError the emitter
already carries for a nil arithmetic operand, the existing `sp_nil_arg` answers
the whole shape: it raises Ruby's text for nil and answers the non-nil value, so
every integer arm of `^` stays native.

## CRuby's measured surface (ruby 4.0.9)

    1 ^ nil   -> TypeError: nil can't be coerced into Integer
    nil ^ 1   -> true                       (Object#^, truthiness xor)
    1 ^ :s    -> TypeError: :s can't be coerced into Integer
    1 ^ "a"   -> TypeError: String can't be coerced into Integer
    1 ^ 2.0   -> TypeError: 2.0 can't be coerced into Integer
    1 ^ [1]   -> TypeError: Array can't be coerced into Integer
    1 ^ true  -> TypeError: true can't be coerced into Integer

Only the NIL arm is claimed here: the emitter already folds a statically-known
foreign operand to Ruby's text (the `cr_num_foreign_name` / Float-`inspect`
arms above the new one), and a foreign kind the union may also hold stays the
build error it is today. `nil ^ 1` is the RECEIVER position, untouched.

## Discriminating experiment

Hand-patched the emitted `.cr` two ways, both compiled with
`crystal build --release` and compared with CRuby's stdout:

1. an inline single-evaluation test —
   `total = (case __spb0 = x.hash()` / `when Nil then raise
   TypeError.new("nil can't be coerced into Integer")` / `else total ^ __spb0` /
   `end)` plus `class TypeError < Exception; end`. Builds, stdout byte-identical
   (`true` / `2` / `nil`). It works, but it introduces a second spelling of a
   raise the emitter already models, and it inverts the operand order (the
   receiver is emitted after the bound argument), which needs a purity gate.
2. the spelling the emitter ALREADY uses for a nilable arithmetic operand —
   `total = total ^ sp_nil_arg(x.hash(), "nil can't be coerced into Integer")`.
   Same result (`cr_emit_operand_nn_arg` → `sp_nil_arg` is the pre-existing path
   for `1 + nil`), one expression instead of four lines, and Ruby's evaluation
   order is untouched because the receiver is still emitted first.

Chosen: (2). `sp_nil_arg`'s prelude block already appends
`class TypeError < Exception` under `uses_nil_arg`, so no new prelude text.

## Why the existing predicate missed it

`cr_operand_nilable()` already asks `cr_call_may_nil()`, which resolves the
callee through `cr_callee_scope(name, receiver_ty, bare)`. For a POLY receiver
there is no single callee (the site emits one call Crystal resolves per
instantiation), so the call answers 0 and the union reaches `^` unchanged. The
new `cr_bitop_operand_may_nil()` adds exactly that missing fact for a
zero-argument call on a POLY/UNKNOWN receiver: it is true when SOME program
instance method of that name answers nil (`an_tail_answers_nil` /
`ret_obj_may_nil`), the "may" direction the gate needs. It is applied only at
the `&`/`|`/`^` sites, because widening `cr_operand_nilable` itself would change
every arithmetic operand of that shape.

## Result

`test/hash_boxed_with_nullable_user_hash.rb` BUILDFAIL→PASS, byte-identical to
CRuby. A separate probe (`total ^= x.hash` where `Tag.new(nil)` IS reached)
raises `Unhandled exception: nil can't be coerced into Integer (TypeError)` with
empty stdout and exit 1 — CRuby's observable answer.

## Dead end recorded

A probe that only ever constructs `Tag.new(nil)` is REFUSED before the operator
(`an instance variable with a poly/unknown type`), so the nil arm cannot be
exercised that way; the mixed literal must give `@name` a `String | Nil` type.
