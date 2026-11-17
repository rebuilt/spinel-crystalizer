# A scalar|String union receiver's transform reads

Date: 2026-11-17 (driver iteration 3)

## (n1) `String#slice!` on a plain mutable `SpStr` — DISPROVED

The handoff read `test_string_slice_bang_frozen`'s twelve sites as one text
("receiver the mutable-String model does not carry") fixed by adding
`cr_read_is_spstr` to `cr_recv_is_spstr_slice`. Two measurements say otherwise.

```
$ SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/string_slice_bang_frozen.rb -S
spinel-crystal-why: String#slice! on a receiver the mutable-String model does not carry
... (x4)
spinel-crystal-why: method 'delete_prefix!' is not in the Crystal subset
spinel-crystal-why: method 'delete_suffix!' is not in the Crystal subset
...
spinel-crystal-why: String#slice! with a Regexp or other non-integer/non-string argument
spinel-crystal-why: String#slice! with a non-integer start/length pair
unsupported=12
```

Splitting the file at its blank blocks:

```
$ awk 'NR>=57&&NR<=65' test/string_slice_bang_frozen.rb > t2.rb   # t = +"hello world"; t.slice!(...)
$ awk 'NR>=67'          test/string_slice_bang_frozen.rb > u2.rb   # u = +"abcdef"; p u.slice!(...)
$ bin/spinel --target crystal t2.rb -S   -> unsupported=0
$ bin/spinel --target crystal u2.rb -S   -> unsupported=0
```

Both the `+`-produced mutable locals already emit, and `p u.slice!(/e/)` /
`p u.slice!(/(a)/, 1)` are already claimed. `cr_read_is_spstr` is literally
`nameset_has(&g->spstr_locals, n)` — the same test `cr_value_is_spstr` makes for
a local read — so the proposed arm is a NO-OP.

The remaining ten sites are `s = "hello"` (a plain literal local): CRuby 4.0.9
*without* `--enable-frozen-string-literal` mutates it and the file's own oracle
prints `nil nil nil "" ...`, so the honest fix is the parked immutable-String
mutator model (the declaration and every later read must agree on the mutated
value), not a `slice!` arm. `cmp -s`-level proof:

```
$ ruby test/string_slice_bang_frozen.rb   -> nil / nil / nil / "" / "e" / ...
$ ruby --enable-frozen-string-literal ... -> can't modify frozen String: "hello" (x4)
```

So (n1) was recorded as disproved and (n2) was taken in the same turn.

## (n2) A poly/union ELEMENT read as a transform receiver — LANDED

`test/boxed_transform_poly_answer` emits `x = ARGV.size > 0 ? 1 : s` where `s`
is a mutable `SpStr`, so `x` is `Int64 | SpStr`. Seven transform reads had no
union form:

```
$ bin/spinel --target crystal test/boxed_transform_poly_answer.rb -S | crystal build ...
In p.cr:1783:8
Error: undefined method 'strip' for Int64 (compile-time type is (Int64 | SpStr))
```

The emitted line was
`r = [x.strip(), sp_center_s(x, 14, "*"), x.b(), sp_case_op0(x, "swapcase"),
sp_delete_any(x, "-"), x.squeeze(), x.tr_s("x", "y")]`: three helpers pick
their GENERIC arm for a union argument (raising even for the SpStr value), and
`strip`/`b`/`squeeze`/`tr_s` have no helper at all.

Probes (Crystal 1.21):

```
$ crystal run api.cr    # " aaxxb  ".squeeze / .strip / .delete("x") / .tr("a","b")
" axb "   "aaxxb"   " aab  "   " bbxxb  "     # all agree with Ruby's spelling
```

`SpStr` already has `strip`/`squeeze`/`b`? — only `strip` (a String answer);
`s.squeeze` on an `SpStr` was itself a build error, so the read surface is
built here, not reused.

Design: every answer is a FRESH mutable String — Ruby's transforms answer new
Strings, and this program then appends to each answer (`e << "."`), which on a
`String` is Crystal's immutable-value refusal. So the helpers answer `SpStr`,
and `r` is emitted uniformly `Array(SpStr)`.

Gate: `cr_recv_scalar_str_union` — the receiver is an `if`/ternary (or a local
whose only write is one) with a String-ish arm beside a NON-String scalar arm
(`TY_INT`/`TY_FLOAT`/`TY_SYMBOL`/`TY_NIL`/`TY_BOOL`/`TY_STRING`). No container
can hide in such a union, which is what makes the run-time `case` dispatch
honest; requiring exactly one String-ish arm keeps a definite-String read on its
old spelling. `delete` is claimed only for a one-byte literal selector without
`^` (Ruby treats the selector as a set, Crystal's `delete(chars)` as a char
set), `center` for `(Int, String)`, `tr_s` for two String arguments (reusing the
existing `SpTr.translate_squeeze`, which iteration 1's probe tables validated).

Emitter: one arm at the top of `cr_emit_call_special` (before the
`ljust/rjust/center` and `delete` arms, or those claim first). Helpers behind
their own `uses_strxr` flag, delegating to `sp_str_strip` / `sp_str_swapcase` /
`sp_center_s` / `SpTr` (setting those flags), with Ruby's NoMethodError text for
any other run-time kind.

Measured:

```
manifest delta: EXACTLY one program (test_boxed_transform_poly_answer, hash-only)
$ crystal build ... && diff -u <(ruby test/...rb) <(./p2.bin)   -> IDENTICAL
$ scripts/crystal_corpus.sh subset.txt  -> PASS 1
49-program check of every non-PASS program mentioning squeeze/swapcase/tr_s:
  the only transitions are the target (BUILDFAIL->PASS) and the two gains the
  committed 1,991 baseline has not counted yet (test_loop_size_hoist_mutators,
  test_string_squeeze_empty_set) — no new status move.
```

Gate green: build, refusal gate, manifest 2,154 emitted / 9,159 (a PASS that was
a BUILDFAIL keeps the emitted count), inventory clean
(32 rows), ledger `agree=117 refuse=17 diverge=0`. 0 new DIFF, nothing owed.
