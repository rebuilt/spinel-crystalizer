# 2026-11-30 — safely-navigated push on a nil receiver (phase n152)

## Item

`test/step_prelude_order.rb` line 36:

```ruby
n = [nil, [1]][0]
r10 = n&.push(begin; $log << :begin; 2; end)
show :safe_nav_nil, r10
```

At HEAD `8505d9ab7` the program is a recorded BUILDFAIL: the emitted `.cr` has

```crystal
n = [nil, [1_i64]][0_i64]?
r10 = n.tap { |__spz0| sp_store_any(__spz0, ((SpGlob.log.not_nil!.<<(sp_box(:begin))
2_i64
)));  }
```

The boxed-store path in `cr_emit_poly_call` (the `tap` wrap) is chosen before
any safe-navigation test, so `sp_store_any` receives a nilable receiver and no
overload accepts it. Nothing in the poly-call path consults `nt_safe_nav`.

## CRuby probe (4.0.9, the oracle)

`probe.rb`:

```ruby
$log = []
n = [nil, [1]][0]
p n&.push(begin; $log << :begin; 2; end)   # nil
p $log                                      # []  (argument NOT evaluated)
a = [1]
p a&.push(2)                                # [1, 2]
p [nil, {"k" => 1}][0]&.fetch("k", 3)       # nil
p [[nil, [1]][0]&.push(9)]                  # [nil]
p nil&.push(($log << :z; 7))                # nil
p $log                                      # []
```

## Hypothesis and cheapest discriminating program

`<recv>.try { |t| t.tap { |x| sp_store_any(x, args) } }` is Ruby's `&.` for
this shape: `try` answers nil and never runs the block when the receiver is
nil (so the arguments are not evaluated), and `tap` answers the receiver
otherwise. Crystal narrows the `try` block parameter to the non-nil type, so
the store resolves.

Hand-patched the emitted `.cr` (only the `r10` line), built it, and diffed
against CRuby:

```sh
crystal build --release -o prog2.bin prog2.cr
./prog2.bin > got.out; ruby test/step_prelude_order.rb > ref.out
diff -u ref.out got.out     # IDENTICAL (whole file, all 11 lines)
```

## Change

`src/codegen_crystal.c`, the boxed-store arm of `cr_emit_poly_call`:

- `int sn = nt_safe_nav(g->nt, id);` and a `__crsnN` temp when set;
- the plain receiver read is emitted with `nil_ok = 1` under `sn` (the read
  must not assert a nilable slot);
- the wrap becomes `.try { |__crsnN| __crsnN.tap { |__spzN| ... } }` when
  `sn`, unchanged `.tap { |__spzN| ... }` otherwise;
- the closing brace count matches.

The lift arms (fresh literal / fresh builtin array) need no change: their
receiver is non-nil, and wrapping them in `try` is an identity.

## Result at HEAD of this turn

`test/step_prelude_order.rb` REFUSED/BUILDFAIL → **PASS**, byte-identical to
CRuby 4.0.9, all 11 printed lines. Manifest delta: exactly that program (the
only corpus program whose poly store path carries `nt_safe_nav`).
