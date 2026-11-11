# 2026-11-11 — a constant assigned inside a begin/rescue body (iteration 901)

Item: `test_int_bitwise_raise_operand` (baseline BUILDFAIL). Its only build
error is Crystal's `can't declare constant dynamically`, from

```ruby
begin
  FLAGS = 1 | 2 | (raise "constant operand")
rescue => e
  puts e.message
end
```

Crystal refuses a constant declaration inside a lowered `begin` body; Ruby
accepts it, and the raising RHS simply leaves the constant unassigned.

## Hypothesis

The program never reads `FLAGS` and writes it once, so the binding is
unobservable: emitting the statement as an emitter-local with the same RHS
keeps the raise (and its message) and removes the declaration.

## Command

```sh
bin/spinel --target crystal test/int_bitwise_raise_operand.rb -S > /tmp/exp/ib/prog2.cr
crystal build --release -o prog.bin prog2.cr
./prog.bin > got.out; diff -u test/int_bitwise_raise_operand.rb.expected got.out
```

Before (HEAD): `FLAGS = (1_i64 | 2_i64) | (raise(...))` → `can't declare
constant dynamically`.
After (emit `__spc_FLAGS = ...` while `g->in_begin_block` and
`cr_const_only_write(name)`): the program builds and its stdout matches
`test/int_bitwise_raise_operand.rb.expected` byte for byte (all five message
lines, including the four that already agreed).

## Conclusion

Land it: `in_begin_block` is set around both `NK_BeginNode` emission sites (the
statement form and the value form), and the constant arm emits an
`__spc_<NAME>` local only when the constant is written exactly once and read
nowhere in the program; any other nested constant assignment keeps its old
spelling (still a named build error, no silent change).

Mutating comparator / value identity: not needed — the constant is never read,
so no other site observes the binding.
