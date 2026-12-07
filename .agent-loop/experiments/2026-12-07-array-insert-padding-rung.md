# 2026-12-07 — n315: `Array#insert` past the end, and what Ruby does at a negative index

Iteration 30. The handoff's n314 note claims Ruby's `insert` needs work for both
the **past-the-end** and the **negative** index form. The whole rung rests on
that table, so it was measured first.

## 1. CRuby 4.0.9's `Array#insert` (probe `/tmp/opencode/n315/cmp.rb`, `ruby` in PATH)

`a = [1, 2]`:

| call | Ruby's answer |
|---|---|
| `a.insert(-3, 9)` | `[9, 1, 2]` |
| `a.insert(-2, 9)` | `[1, 9, 2]` |
| `a.insert(-1, 9)` | `[1, 2, 9]` |
| `a.insert(0, 9)` … `a.insert(2, 9)` | plain insert (`[1, 2, 9]` at 2) |
| `a.insert(3, 9)` | `[1, 2, 9]` (answer is the array, not nil) |
| `a.insert(5, 9)` | `[1, 2, nil, nil, nil, 9]` |
| `a.insert(20, 9)` | `[1, 2, nil × 18, 9]` |
| `a.insert(-4, 9)` | `IndexError: index -4 too small for array; minimum: -3` |

**The handoff's premise is wrong in one half:** Ruby does NOT pad in front — a
too-small negative index is `IndexError`. Padding only happens for
`index > size`. Crystal 1.19.1 agrees with Ruby for every index in
`[-len-1, len]` (diffed both binaries for -6..7 over `[1,2,3]`), so the emitter's
"the native form already agrees there" is right and the refusal text that said
otherwise is corrected.

So the rung is exactly: **`index > size` grows the array with nil holes** —
Ruby's nil-extension carrier.

## 2. The carrier the emitter already has

`cr_scan_gap_arrays` widens a literal-backed local to `Array(T?)` when a *hole
proof* exists (a literal `[]=` whose index is past the literal's length), the
literal then emits `[e, …] of T?`, and `cr_emit_index_write` emits
`sp_arr_gap_store`, which grows with nils (`test_or_default_never_nil` and
`test_nil_narrowing_flag_window` are its canaries). `insert` was invisible to
that pre-pass — `cr_scan_gap_arrays`' walk saw only `[]=`.

Three pieces make the call visible: (a) a hole recognizer for the two-argument
`insert` used at the declaration and at the rebind arm, (b) `"insert"` accepted as
a nil-tolerant read by `cr_gap_read_ok`, and (c) an emission arm whose
form-1 (index inside `[-n-1, n]`, value of the class the array already holds) is
the native `.insert` and whose other definite shapes go through a gated
`sp_arr_ins_pad` that reproduces Ruby's rule for every index, IndexError texts
included. `cr_static_array_len` must refuse to name the length of an array with
an `insert` of its own, or a past-the-end `[]=` behind it would be proven safe on
a stale length and Crystal would raise `Index out of bounds`.

## 3. Measured, with the current tree

```
w1: s = ["a", "b"]; s.insert(4, "z")   -> REFUSED
w2: s = %w[a b];    s.insert(4, "z")   -> REFUSED
w3: b = [1, 2, 3];  b.insert(5, 8)     -> EMITS (and prints 1 2 3 nil nil 8, byte-identical)
```

so the Integer-element case reaches the widened carrier and the **String-element
case does not** — that asymmetry inside `cr_insert_gap_index`/`cr_recv_gap_array`
is the concrete next probe for whoever finishes this item.

A hand-written receiver of the same carrier does work (`gs.rb`:
`s = ["a","b"]; s[4] = "z"` prints `["a", "b", nil, nil, "z"]` byte-identical),
which is what makes the asymmetry a bug in the hole proof rather than a model gap.

## 4. Why nothing was committed

`src/codegen_crystal.c` was modified at 08:45 and `bin/spinel` rebuilt at 08:46
**while this session was editing it**: the tree then held a different, coherent
version of `cr_insert_lit_array`/`cr_insert_ruby_form` (gap-model-aware, via
`cr_recv_gap_array` + `cr_recv_pin_kind`) that this session never wrote, and two
`scripts/agent_loop.sh` processes are running (PID 548362 and 3268828) with
`.agent-loop/logs/20261207-072751-iter030.log` growing. Under the one-writer rule
this session committed nothing; the details and the unblock are the 2026-12-07 row
in `.agent-loop/BLOCKERS.md`. What the tree was left in: builds clean,
`crystal_reject_test.sh` PASS, `crystal_emission_manifest.sh check` PASS
(2,901 emitted / 6,258 refused), `crystal_diff_inventory.sh` rc=0,
`crystal_status.sh --check` unchanged (claim still `measured=20261207-023402`,
2,727 PASS).

Reproduce the probes (the harness note matters — `2>&1` into the `.cr` merges the
`[spinel-crystal] classes=…` diagnostic and produces a bogus
`unexpected token: "classes"`):

```sh
bin/spinel --target crystal w1.rb -S > w1.cr 2> w1.err
crystal build --release -o w1.bin w1.cr && ruby w1.rb | diff -u - ./w1.bin.out
```

## 6. Reconciled at iteration 31 (2026-12-07) — landed as CORPUS-NEUTRAL

The tree's version of the rung (the gap-model-aware `cr_insert_lit_array` +
`cr_insert_ruby_form`, which this session had found already present) was committed
instead of re-derived, after re-measuring it end to end. Nothing else was in flight:
`git status --short` was exactly `M src/codegen_crystal.c` plus this note.

**The insert table, re-measured side by side.** `cmpins.cr` prints
`[1,2,3].insert(i, 8)` for `i` in `-7..7`, rescuing the error text; `ruby` gives the
same program's shape. Diffing the two answers:

| index | CRuby 4.0.9 | Crystal 1.19.1 |
|---|---|---|
| `-7 … -5` | `IndexError: index -5 too small for array; minimum: -4` | `IndexError: Index out of bounds` |
| `-4` (= `-len-1`) | `[8, 1, 2, 3]` | `[8, 1, 2, 3]` |
| `-3 … 3` | inserts | **identical** |
| `4 … 7` | pads with nils: `[1, 2, 3, nil, 8]` | `IndexError: Index out of bounds` |

So the two languages AGREE on the whole closed range `[-len-1, len]` — including the
front insert at `-len-1`, which the handoff had described as a "pad at the front" — and
differ only past the end. Both also RAISE below `-len-1`, only with different text, so
the emitter must never produce that shape: `cr_insert_ruby_form` returns 0 (a named
refusal) for it. The pre-existing boxed helper `sp_store_insert_ruby` already uses Ruby's
own rule (`pos = n + 1 + i`, text `minimum: -(n+1)`); the new typed helper's negative
branch (`len + i`, `minimum: -len`) is the `[]=` rule and is unreachable while form 2
requires `i > n`.

**Emitted probes, byte-identical to CRuby** (each `-S` into a file, `crystal build
--release`, compared with `ruby`):

| probe | answer |
|---|---|
| `b = [1, 2, 3]; b.insert(5, 8)` | `[1, 2, 3, nil, nil, 8]` |
| `f = [1.0, 2.5]; f.insert(4, 3.0)` | `[1.0, 2.5, nil, nil, 3.0]` |
| `q = [1, "x"]; q.insert(4, :y)` | `[1, "x", nil, nil, :y]` (boxed carrier) |
| `-3 / -1 / 2 / 4 / 0` + `f[5] = 7` on one array | Ruby's mixed answer |
| `s = %w[a b]; s.insert(4, "z")` | Ruby `["a", "b", nil, nil, "z"]`; emitter: named refusal |

**Why the String probe refuses.** `cr_scan_gap_arrays` drops a literal whose element
`cr_value_is_spstr` calls a mutable String. The corpus oracle runs CRuby WITHOUT
`--enable-frozen-string-literal` (see phase n815, which exploits exactly that), so every
String LITERAL is mutable and a String-element array can never take the widened
`Array(T?)` carrier. That, not the index, is `test_array_insert_pads_nil`'s blocker; it is
the 2026-12-07 row in `.agent-loop/BLOCKERS.md`.

**A latent divergence, proven PRE-EXISTING.** `q = [:a, :b]; q.insert(4, :z)` emits
`sp_store_insert_ruby(q, 4_i64, :z)`. Crystal selects the `forall T` overload for the
concrete `Array(Symbol)` and that overload does not pad, so the program dies with
`IndexError: Index out of bounds` where Ruby answers `[:a, :b, nil, nil, :z]`. HEAD was
built into a throw-away worktree (`git worktree add /tmp/…/headwt HEAD && make
bin/spinel`) and emits a file byte-identical to this tree's — the boxed-store arm fires on
the node's `TY_POLY_ARRAY` even though the emitter spells a concrete array. Not caused
here, not fixed here.

**Bookkeeping.** Gate green: build, `crystal_reject_test.sh` PASS, manifest check rc 0 at
2,901 emitted / 6,258 refused (UNCHANGED against n314's manifest — no corpus program
reaches the new arms, so 0 PASS is claimed), inventory rc 0 at 38 rows,
`agree=180 refuse=18 diverge=0`. The five subset programs that exist in the corpus
(`test_array_insert_pads_nil`, `test_iter_bound_evaluated_once`,
`test_return_unify_int_vs_pointer`, `test_array_concat_typed_nil_operand`,
`test_obj_array_map_element_root`) re-ran 4 PASS / 1 REFUSED, identical to their baseline
rows.

**Harness traps that cost time on this rung** (all three produce a wrong "result", not an
error): `scripts/crystal_corpus.sh` wants list entries shaped `test/<name>.rb`, and a bare
name or a `test_test_*` path REFUSES every program; `-S` must go to a file with stderr
separate, because `2>&1` merges the `[spinel-crystal] classes=…` diagnostic into the `.cr`;
and WITHOUT `-S` the compiler writes a file named after the program and prints `Wrote X`
while leaving stdout empty — which reads exactly like "emitted nothing".
