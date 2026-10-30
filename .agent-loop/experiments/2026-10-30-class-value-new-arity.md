# The class-value `new` arity gap (iteration 299) -- measured, not landed

## Finding

Three of the sixteen REFUSED→BUILDFAIL programs that the `Box` mangling exposed
(iteration 292) fail on `wrong number of arguments for 'Sp_Box.new' (given 1,
expected 0)`:

```
test_dynamic_new_skips_modules   class Box (no initialize); [Box].map { |c| c.new(3).n }
test_poly_each_receiver_gc_root  b.join(Sp_Box.new(1))
test_user_join_on_block_param    bag.add(Sp_Box.new(sp_str_plus(...)))
```

The last two are ordinary `Box.new(1)` calls on a class with no `initialize`;
Ruby raises `ArgumentError("wrong number of arguments (given 1, expected 0)")`,
and the programs expect (or rescue) that raise. The emitter adds a synthesized
zero-argument `initialize` (the ivar seed), so Crystal rejects the call at
compile time instead of raising at run time.

The first is a *class value*: `[Box].map { |c| c.new(3) }` emits
`c.new(3_i64)` on a `Sp_Box.class` value, where Crystal's `Class#new` again
requires a matching constructor.

## Why it is not a one-line fix

The translation Ruby performs is a RUNTIME arity check on the constructor:
`X.new(args)` where `X` has no `initialize` raises, whatever the argument
values. To emit that exactly the emitter must know, at each call site, that the
class has no real `initialize` (`cr_class_init_in_body` answers for a constant
receiver) and then emit a raise instead of the constructor call. The constant
receiver case is easy; the class-value case (`c.new(3)` where `c` comes from a
list of classes) needs a per-class arm in the class-value `new` dispatch, and
that dispatch does not exist yet (the call is emitted natively).

An attempt to key the fix on the receiver's class value ran into the analyzer's
TY_CLASS carrying no class id for a block parameter, so the guard cannot be
stated today.

## Result

No source change; the tree stays at `84174e735` and the counts at **PASS
1,197**, DIFF 57, BUILDFAIL 329, REFUSED 6,356. The item is recorded as the
next cheap rung once the class-value `new` dispatch exists; the three programs
are otherwise ready.
