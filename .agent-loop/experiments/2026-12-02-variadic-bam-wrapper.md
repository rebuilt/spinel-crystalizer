# Variadic `__bam_N` wrapper (iteration 15, 2026-12-02)

## Hypothesis

A bound builtin Method whose call sites disagree (`s.method(:[])` called with
1, 2 and 3 arguments) gets a synthesized wrapper with a rest parameter
`def __bam_N(__bam_r, *__bam_a)` whose body is the analyzer's run-time arity
dispatch (`splat_dispatch_on_length`). n199's call-site arm declines it, so the
program refuses at `__bam_12`.

Two spellings were compared:

(a) emit the wrapper DEF itself (allow `__bam_` through the emitter's `__`
    skip) and call it with the bound receiver as argument 0;
(b) keep the call-site spelling: read the accepted counts out of the wrapper's
    own synthesized dispatch chain, and emit the direct builtin call (which
    every receiver gate and index spelling already handles) or Ruby's static
    `ArgumentError` text.

## Commands and results

The rest parameter makes (a) fail in Crystal: each call site instantiates the
generic method at its own tuple arity, so the dispatch arm that indexes a
higher slot is a COMPILE error at the shorter instantiation.

```
$ cat /tmp/exp/bamvar/t1.cr   # hand-written wrapper shape
def f(r : String, *a)
  if a.size == 2 then r[a[0], a[1]]
  elsif a.size == 1 then r[a[0]]
  else raise ArgumentError.new("...")
  end
end
$ crystal build /tmp/exp/bamvar/t1.cr
Error: index out of bounds for Tuple(Int32) (1 not in -1..0)
```

The direct-call spelling (b) is already exact for the in-range counts:

```
$ bin/spinel --target crystal /tmp/exp/bamvar/direct.rb -S
p(s[1_i64])                      # "e"
p(sp_mut_slice(s, 1_i64, 3_i64)) # "ell"
```

but an out-of-range count is emitted verbatim and Crystal rejects it
(`wrong number of arguments for 'SpStr#[]' (given 3, expected 1)`), so the
emitter must print CRuby's text itself.

```
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/method_call_shared_string_index_arity.rb -S
spinel-crystal-why: a compiler-synthesized helper call (`__bam_12`)   (x3)
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/bound_operator_method_arg_count.rb -S
spinel-crystal-why: a compiler-synthesized helper call (`__bam_21`) ... (x11)
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/bound_builtin_method_forwards_args.rb -S
spinel-crystal-why: method 'method' is not in the Crystal subset
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/method_object_poly_builtin_receiver.rb -S
spinel-crystal-why: a compiler-synthesized helper call (`__bam_21`) ... (x10)
```

## Conclusion

(b) is the viable spelling. The wrapper body's dispatch arm counts are readable
from the NodeTable (the `if __bam_a.length == N then __bam_r.[](...)` chain that
`splat_dispatch_on_length` built), so the emitter can claim the call site
without a shared-code change:

- no splat, count in [lo, hi]  -> direct builtin call (`name = body call name`,
  receiver kept): every index/store gate applies as written out;
- no splat, count outside     -> Ruby's `wrong number of arguments (given N,
  expected lo..hi)` printed statically;
- a site with a SplatNode     -> still refused: the spread needs the wrapper's
  own run-time dispatch over a Crystal Array, which is the next rung
  (`bound_operator_method_arg_count`);
- a receiverless rest wrapper (`method(:puts)`) -> still refused;
- a BOXED (`bam_poly`) receiver -> still refused (needs the Method VALUE model,
  as do `.arity`/`.name` in `method_object_poly_builtin_receiver`).
