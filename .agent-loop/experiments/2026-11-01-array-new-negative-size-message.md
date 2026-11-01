# `Array.new`'s negative-size message

Date: 2026-11-01 (iteration 442).

## Question

`test/array_new_size_before_literal_fill.rb` is a baselined DIFF (fixable,
family `array-index-semantics`). The test records the evaluation order of
`Array.new(size(n), literal_fill)` and ends:

```ruby
begin
  Array.new(size(-1), [fill(5)])
rescue ArgumentError => e
  $log << e.message
end
p $log
```

CRuby's last log entry is `"negative array size"`.

## Measurement

```sh
bin/spinel --target crystal test/array_new_size_before_literal_fill.rb -S
crystal build --release -o p.bin p.cr && ./p.bin
```

The emission is the raw call `Array.new(size(-1_i64), [fill(5_i64)])`, and the
only difference in the whole output is the message text:

```
-[:size, :fill, ..., "negative array size"]
+[:size, :fill, ..., "Negative array size: -1"]
```

So the evaluation order (iteration 358's work) already agrees; Crystal simply
words its own ArgumentError differently. Ruby also evaluates the FILL value
before the size check (the log shows `:size, :fill` for the failing call), so a
check placed before the arguments would reorder side effects.

## Implementation

Two pieces:

1. A gated helper that takes both operands (Crystal evaluates call arguments
   left to right, then the helper checks, which is Ruby's order):

   ```crystal
   def sp_arr_new(n : Int, v : T) : Array(T) forall T
     raise ArgumentError.new("negative array size") if n < 0
     Array(T).new(n, v)
   end
   ```

2. `cr_emit_call`: a two-argument `Array.new` on the builtin `Array` constant
   with an Int/BigInt size emits `sp_arr_new((size), (default))`. A literal
   non-negative size cannot raise and keeps the raw `Array.new` spelling, so
   the common `Array.new(2, x)` emission does not move.

## Result

Manifest delta is 2 programs: the target and `test_narrowed_element_local_pin`
(the same status before and after -- its dynamic size now goes through the
helper). A targeted run of both:

```
PASS        test_array_new_size_before_literal_fill     (was DIFF)
PASS        test_narrowed_element_local_pin             (was PASS)
```

The target is byte-identical to CRuby, including the message and the fill's
side effect order (`:size, :fill, "negative array size"`). No PASS regression,
no new DIFF. Gate green (inventory 105/105, ledger agree=107 refuse=19
diverge=2).

Expected at HEAD: **PASS 1,387**, DIFF **103** (12 fixable), BUILDFAIL 320,
REFUSED 7,347. Next item: the other fixable DIFF rows (`boxed_string_to_i_cruby`
needs Ruby's underscore-tolerant String#to_i) and the remaining concat
element-type programs.
