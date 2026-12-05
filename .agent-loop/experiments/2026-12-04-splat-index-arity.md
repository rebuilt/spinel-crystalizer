# n258 — the splatted `index`/`rindex` dispatch (`test_splat_index_runtime_length`)

## Item

`test_splat_index_runtime_length` (BUILDFAIL at `wrong number of arguments for
'String#index'`) calls `a.index(*args(k))` on an Array and
`s.index(*args(k))` on a String, then chains `.to_a` on the blockless form.

Measured at HEAD:

```
bin/spinel --target crystal test/splat_index_runtime_length.rb -S   # emits
```

The analyzer's `expand_static_splat_args` had already lowered each splat into a
count ladder (`size == 0`, `== 1`, `== 2`, else `raise ArgumentError`), and the
C backend is Ruby-faithful because every arm reaches a C runtime function that
checks its own count. The Crystal emitter took each arm as a native call, so:

* `a.index(x, y)` (an Array, 2 args) compiled to an Array#index overload that
  does not exist (Ruby raises `given 2, expected 0..1`);
* `s.index()` (a String, 0 args) compiled to a String#index overload that does
  not exist (Ruby raises `given 0, expected 1..2`);
* the splat element read `__spls[i]` has the array's whole element union as its
  Crystal type (the analyzer types it TY_POLY), e.g. `Array(String | Int64)`
  for `args("l", 3)`, so even the VALID arms did not compile;
* `.to_a` on the ladder's value had no member that answers it (the value is
  `Int32 | SpIndexEnum | Nil`).

## Design

Three pieces, all gated to the splat expansion:

1. the analyzer marks each arm CallNode (`splat_arm = 1`) and keeps the original
   method name on the `itself(<paren>)` alias (`splat_dispatch`). Metadata only
   — no decision reads it on the C path.
2. an arm whose count is outside the receiver kind's range (String 1..2, Array
   0..1) emits Ruby's `ArgumentError` after evaluating the receiver and the
   arguments in order — the same sequence shape the round/floor arm uses.
3. an in-range arm whose pattern/offset/value is a splat element goes through a
   gated helper: `sp_str_index{1,2}`/`sp_str_rindex{1,2}` follow Ruby's pattern
   conversion (String/Regexp, else TypeError with `sp_conv_name`) and convert a
   two-argument offset FIRST (Ruby's rb_str_index calls NUM2LONG first; nil is
   `no implicit conversion from nil to integer`, Float truncates);
   `sp_arr_index1`/`sp_arr_rindex1` compare with `sp_val_eq` (Ruby's `==`,
   rb_equal, not eql?).
4. `.to_a`/`.entries` on the marked dispatch node takes `sp_idx_to_a`: the
   SpIndexEnum arm answers its runs, nil answers `[]`, an Integer raises Ruby's
   NoMethodError.

Early gates measured and rejected: gating on the argument's TY_POLY alone
(regressed `test_range_local_passed_to_call`, a PASS: `[1, s].index(s)` with a
Range element was routed through `sp_val_eq`, which has no Range arm), and
matching `__spls`-named element reads only (the loop's splat operand is the
block parameter `x__bpN`, so the target still did not build).

## Measurement

Manifest delta is exactly one program: `test_splat_index_runtime_length`. Its
emitted `.cr` is byte-identical to CRuby's answer for all 15 lines.

The 176-program `.index`/`.rindex` family (every `test/*.rb` mentioning either
name) runs 45 PASS / 131 REFUSED with exactly one transition:
`test_splat_index_runtime_length` BUILDFAIL→PASS, 0 PASS regressions, 0 new
DIFF. Canaries `test_array_index_blockless_enum`, `test_array_index_block`,
`test_splat_builtin_predicate_family`, `test_array_fold_delete_flatten_rindex`,
`test_range_local_passed_to_call` all hold PASS.

Gate green (agree=177). `make test` (forced by the analyzer edit) has the
pre-existing environment failures only (libcrypt `-lcrypt`, spawn/pty), verified
identical at HEAD with the change stashed.

Next seam of the sibling `test_splat_gsub_runtime_length` (unchanged BUILDFAIL):
Ruby's blockless `gsub` answers an Enumerator while Crystal's answers a String;
that is the same SpIndexEnum-shaped value model for gsub/sub.
