# 2026-12-06 — the value-position `uniq!` temp: swapped printf arguments (n304)

## The defect, and how it was named

Iteration 298's `hash` census recorded, for `test/poly_array_uniq_bang_dups.rb`,
a BUILDFAIL whose text is not about `hash` at all:

    Error: undefined local variable or method '__spubn1' for top-level

`__spub*` is the emitter's own temp pair for a `uniq!` in VALUE position (Ruby
answers `nil` when the call removed nothing, the receiver otherwise, so the arm
binds the receiver once and answers it against the size it had). The name said
the BINDING of the size temp never happened where its READ is.

## Hypothesis

`buf_printf`'s argument list for the second half of the format string is out of
step with the format's conversions — the temp NAMES are passed in the wrong
order, so the receiver temp is overwritten by `__spubn<size>.size` instead of
the size temp being bound from the receiver.

## Discriminating program

The two `uniq!` value-position arms live in `cr_emit_call_special`:

* the `sp_uniq_eql(...)`/`replace` arm (receiver kind POLY / UNKNOWN /
  POLY_ARRAY, not a boxed SpValue, not pinned), and
* the sibling `.uniq!` arm (a concrete `ty_is_array` kind), which the PASSing
  `test_array_set_ops_large` reaches.

Cheapest discriminator: emit one program per arm and read the emitted line.

```sh
make -j"$(nproc)" bin/spinel                     # rc=0, bin mtime > src mtime
printf 'a = [3, 1, 3, 2, 1]\nr = a.uniq!\np r\np a\n' > p1.rb
bin/spinel --target crystal p1.rb -S             # concrete Array -> sibling arm
bin/spinel --target crystal t2.rb -S             # mixed literal -> the replace arm
```

Result (pre-fix binary):

    # sibling arm (concrete Array) — CORRECT, and it builds:
    r = (__spub0 = a; __spubn1 = __spub0.size; __spub0.uniq!; __spub0.size == __spubn1 ? nil : __spub0)

    # the `replace` arm — BROKEN:
    r = (__spub0 = a; __spub0 = __spubn1.size; __spub0.replace(sp_uniq_eql(__spub0)); __spub0.size == __spubn1 ? nil : __spub0)
    ^ Crystal: undefined local variable or method '__spubn1' for top-level

So the sibling arm proves the intended spelling and the `replace` arm proves the
defect: `__spubn1` is READ but never assigned, and the second statement
re-ASSIGNS the receiver temp `__spub0`, destroying the receiver binding the rest
of the expression reads. It cannot be a wrong answer — the name is undefined, so
every program that reaches the arm is a BUILDFAIL. That also means nothing at
HEAD emits it (the manifest contains no value-position `replace(sp_uniq_eql`
row), which is why the defect survived: the programs that would reach it are all
refused one construct earlier, `hash` among them.

Root cause, at the printf:

    buf_printf(b, "; %s = %s.size; %s.replace(sp_uniq_eql(%s)); "
                  "%s.size == %s ? nil : %s)", tn, nn, tn, tn, tn, nn, tn);
    //              ^^  ^^^  the first two conversions are `<size> = ` and
    //                       `<recv>.size`, but the args give `<recv> = ` and
    //                       `<size>.size` — swapped.

## The fix, and its measurement

One change: the first two arguments are swapped (`nn, tn, ...`), matching the
sibling arm and the format. Nothing else in the emitter moves.

Post-fix emission of the same program:

    r = (__spub0 = a; __spubn1 = __spub0.size; __spub0.replace(sp_uniq_eql(__spub0)); __spub0.size == __spubn1 ? nil : __spub0)

Validation program `t3.rb` — a mixed-Array `uniq!` in value position four times,
with no user `eql?`/`hash` so it is entirely inside the supported subset and the
arm actually fires (`grep -c 'replace(sp_uniq_eql' t3.cr` = 4):

    crystal build -o t3.bin t3.cr     # rc=0 (pre-fix: undefined '__spubn1')
    ./t3.bin > g3.txt; ruby t3.rb > r3.txt; diff -u r3.txt g3.txt   # IDENTICAL

It covers both answers Ruby has: the receiver when something was removed
(`a`, `b`'s first call, `d`, `e`) and `nil` when nothing was (`b`'s second call,
`f.uniq!`), plus the identity line `r.equal?(a)`.

The corpus target itself (`poly_array_uniq_bang_dups`) stays REFUSED — its own
first obstacle is `def hash = k.hash`, which iteration 298 measured and
reverted. Deleting ONLY that line (`t2.rb`) is the cleanest before/after for
this fix: the same source emitted by the PRE-fix binary still fails
`crystal build` at line 1906 with `undefined local variable or method
'__spubn1' for top-level`, and emitted by the fixed binary it builds and runs,
differing from CRuby on exactly two lines —

    -2000        +13        # c.size of (0...2000).map { |i| Key.new(i % 13) }
    -K10         +K12       # c.last of that same array

`Key` defines `eql?` on `k` and `hash` on `k.hash`; with the `hash` override gone
CRuby's `uniq` sees 2000 distinct hashes and keeps every element, while
`sp_uniq_eql` decides on `eql?` alone and keeps 13. That is 298's
`uniq_user_eql_hash` cause — CRuby's `Array#uniq` uses the `hash` + `eql?` PAIR —
and it is the `hash` rung's work, not this one's: the arm's own `c.uniq!` line
answers `nil` in both.

## Conclusion — LANDED

0 PASS at HEAD (no emitted program reaches the arm today), one real emitter
defect removed: the arm's whole value position is a guaranteed BUILDFAIL before
and a byte-identical answer after. The manifest is unchanged, which is the
proof that no emitted program reaches it; the fix is what makes the `hash`
rung's programs (and any future mixed-array `uniq!`) buildable at all.

## Frontier census (same turn, for the next item)

`SPINEL_CRYSTAL_WHYS=1` over all 9,159 programs (22 min at `-P12`; the repo's own
`scripts/crystal_obstacle_survey.sh` reproduces the first/only-obstacle tables in
~2.5 min). 6,298 REFUSED, **2,321 with exactly one distinct obstacle**. Top
buckets: unavailable-method by name 454 (largest names `proc` 46, `Complex` 32,
`class` 26, `method` 24, `define_method` 12, `hash` 7), exception-catch mapping
220 (+27 "no equivalent"), poly/unknown ivar 193, lambda/proc 83, pattern
matching 81, 64-bit overflow 67, immutable-String `<<` 56, yielding method + poly
receiver 43, positional keyword hash 42, class value 37, multi-assign non-local
target 36, class-body side effect 35, `SplatNode` 32.

The `gone[]` list (`src/codegen_crystal.c:21486`) — `respond_to?`, `freeze`,
`frozen?`, `send`, `public_send`, refused wherever the receiver is because a
dynamic receiver reaches dispatch and then will not build — is the SOLE obstacle
of **33 programs: 13 `frozen?`, 11 `freeze`, 6 `respond_to?`, 2 `public_send`,
1 `send`**. Aggregator (dedupe the reason at the first `(`, keep programs with one
distinct reason):

```sh
for f in whys/*.log; do
  grep '^spinel-crystal-why' "$f" | sed 's/(.*//' | sort -u | wc -l  # == 1
done
```
