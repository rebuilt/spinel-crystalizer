# The self-holding local's element read / store / push family (iteration 961)

Item: residual of iteration 957. `cr_scan_self_hold_arrays` (954) pins a local
stored into itself (`a.concat(a, a)`) and the binding emits
`sp_boxed_arr(...)`, so the local really IS `Array(SpValue)` — but
`cr_recv_pin_kind` only knew that for the multi-argument `concat` arm (957's
`cr_recv_is_self_hold_boxed`). Every other pin-kind consumer (element read,
element store, `push`/`<<`/`unshift`/`insert`) still answered "ordinary array".

## Hypothesis

Teaching `cr_recv_pin_kind` itself the self-holding answer fixes the whole
family, and the manifest delta is small because the scan only registers the
first binding of a name that appears on both sides of a store.

## Probe (before)

```ruby
a = [1, 2]
a.concat(a, a)
a.push(5)
b = [1]
b.concat(b, b)
b << 6
c = [1]
c.concat(c, c)
c[0] = 9
```

Emitted at HEAD:

```crystal
a = sp_boxed_arr([1_i64, 2_i64])
sp_concat_n_any(a, a, a)
a.push(5_i64)          # expected SpValue, not Int64
b.<<(6_i64)            # same
c[0_i64] = 9_i64       # same
```

`crystal build`: `Error: expected argument #1 to 'Array(SpValue)#push' to be
SpValue, not Int64`. Element READS already worked (`a[0]?` renders as the value
through the `p` arm, and `SpValue`'s operators carry the arithmetic), so the
gain is the write side.

## Change

`cr_recv_pin_kind`'s local branch, after the existing pins and before `return 0`:

```c
if (cr_recv_is_self_hold_boxed(g, recv)) return 1;
```

`cr_recv_is_self_hold_boxed` (957) already carries the `cr_self_hold_value_ok`
proof, and its pin lookup is scope-qualified (`cr_pin_add_local` →
`cr_pin_scope_key`), so a same-named local in another scope is NOT claimed.
Probed: `def foo; a=[1,2]; a.concat(a,a); a; end` beside
`def bar; a=[3]; a.push(4); a; end` emits foo's `a` boxed and bar's `a`
concrete, answering CRuby's two lines.

After: `a.push(sp_box(5_i64))`, `b.<<(sp_box(6_i64))`,
`sp_arr_idx_store(c, 0_i64, sp_box(9_i64))`; `unshift`/`insert` also box and the
probe (which adds `unshift`, `insert`, `a[0]`, `a.size`, a String element array
and negative/out-of-range reads) is byte-identical to CRuby.

## Measurement

`crystal_emission_manifest.sh check` over all 9,159 programs: exactly ONE
CHANGED row, `test_array_spaceship`.

```
ceb92a26… -> 0b3cc259…
```

That program (`r = polys([1, "two"]); r.push(r); p r <=> r`) was BUILDFAIL at
HEAD — the same `Array(SpValue)#push` error — and now compiles and answers
CRuby byte-identically: **BUILDFAIL→PASS**.

Targeted subset (33 programs: the 34 source-level self-hold candidates, minus
one path, plus the two concat canaries): PASS 7 / BUILDFAIL 1 / REFUSED 25, and
against `test/crystal_corpus_baseline.txt` the only transitions are
`test_array_spaceship` BUILDFAIL→PASS (this rung) and
`test_string_concat_value_snapshot` BUILDFAIL→PASS (a stale baseline row:
iteration 917 landed it and this rung does not change its emission — the
manifest says so). No PASS regression, no new DIFF.

## Residual (reached by no corpus program)

- An element read is already correct at HEAD: the `p` arm renders the `SpValue`
  and `SpValue`'s operators cover the arithmetic, so `pin_kind == 1` only makes
  the read spelling explicit where a helper asks.
- A `concat` whose receiver aliases a DIFFERENT local (`x = y; y.push(x)`) is
  still not a self-hold: the scan matches the local read by NAME, which is why
  `x.concat(y, x, y)` works (both are the receiver's name) and `y.push(x)` does
  not register at all. Copying an aliased value would break Ruby's aliasing, so
  that shape stays on the widened-literal path.
- Two same-named self-holding locals in one scope are impossible (the single
  write rule), and in two scopes the first binding is the boxed one while the
  second is not (`!nameset_has(&g->locals, name)`); the pin is scope-qualified
  so the second is not claimed by this answer either.
