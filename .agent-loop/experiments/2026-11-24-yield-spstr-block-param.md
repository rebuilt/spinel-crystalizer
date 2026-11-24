# The block parameter a method yields its mutable String to (2026-11-24, iteration 40)

Item: the YIELD slice of the `<<` bucket — the six call-receiver programs refused
at "method '<<' is not available on this receiver", where the append sits in a
BLOCK whose parameter the callee `yield`s its `String | SpStr` to.

## Hypothesis

Nothing about the def's SIGNATURE is missing: the emitter already spells a
yielding def `def fill(b : String | SpStr, &)` (iteration 39's handoff feared it
would need `&block : String | SpStr ->`), so Crystal already binds the block
parameter to the yielded value's emitted type. The only gap is that the emitter
never ASKS whether a block's first parameter is that yielded value, so the block
body's `s << "z"` falls to `cr_missing_method` and is refused. If the emitter
claims it, the body emits `sp_str_shovel(s, "z")`, which has `SpStr`, `String`
and `String | SpStr` overloads — exactly the type Crystal gives the parameter.

## Discriminating experiment (before touching the emitter)

Emit the target shape with the block appends removed (so nothing is refused),
then hand-patch each block body to append through the shared helper:

```sh
S=$PWD/bin/spinel
$S --target crystal /tmp/opencode/exp/n40/a1.rb -S > a1.cr
# a1.rb = `def fill(b); yield b; b end` + `def render(io); io << "["; yield io;
#         io << "]"; io end`, blocks reading `.length` instead of appending
grep -n 'def fill\|def render' a1.cr
#   def fill(b : String | SpStr, &)
#   def render(io : String | SpStr, &)      <-- the `&` is ALREADY there
python3 -  # b1.cr: replace `s.size()` with `sp_str_shovel(s, "z")` in both blocks
crystal build -o b1.bin b1.cr && ./b1.bin
#   "z"
#   "[x]"                                == CRuby's answer for the append version
```

Conclusion: no signature work is needed, and no `&block : String | SpStr ->`
annotation (the union-of-proc-types trap the handoff recorded is a property of a
NAMED `&block`, which the emitter never emits for a yielding def — it is refused
by name at `cr_emit_method`). One predicate is the whole rung.

## Second question: which yielded values may be claimed

`sp_str_shovel` has arms for `SpStr`, `String` and `String | SpStr` and nothing
else, so a callee that also yields, say, an Integer would give the block
parameter a union with no arm — a build error. And a callee that yields ONLY an
immutable String would make the append answer `s + x` where Ruby mutates in
place: a REFUSED→DIFF, which the gate forbids. So the predicate requires EVERY
`YieldNode` of the callee scope to hand exactly one argument, and that argument
to be the handle or a `String | SpStr` slot (`cr_value_is_spstr` /
`cr_read_is_spstr` / `cr_call_may_spstr_value` / `cr_read_is_spstr_param_slot` /
`cr_ivar_read_is_spstr`). The walk to the block reuses `g->parent`, the same
climb `cr_read_is_spstr_elem_param` uses, stopping at a `DefNode` so a nested
def's own parameter of the same name cannot be claimed.

## Result after the emitter change

```sh
make -j"$(nproc)" bin/spinel
bin/spinel --target crystal test/yield_string_param_block_append.rb -S > t.cr
crystal build --release -o t.bin t.cr && ./t.bin > got.out
ruby test/yield_string_param_block_append.rb > ref.out; diff -u ref.out got.out   # empty
diff -u test/yield_string_param_block_append.rb.expected got.out                  # empty
bash scripts/crystal_emission_manifest.sh generate
#   9159 programs, 2342 emitted (was 2338), 6817 refused (was 6821)
```

The manifest delta is EXACTLY four rows, all `-` → hash (REFUSED → emitted): no
baselined PASS re-emits, so no PASS can regress. Those four, through the corpus
harness:

```sh
printf '%s\n' test/scan_subject_yield_in_block.rb \
  test/setter_temp_beside_block_alias.rb \
  test/string_lent_global_rebound_block.rb \
  test/yield_string_param_block_append.rb > /tmp/opencode/exp/n40/subset.txt
bash scripts/crystal_corpus.sh /tmp/opencode/exp/n40/subset.txt /tmp/opencode/exp/n40/sub 4
#   PASS 3   BUILDFAIL 1
```

- `test_yield_string_param_block_append` REFUSED→PASS, byte-identical to CRuby.
- `test_setter_temp_beside_block_alias` REFUSED→PASS.
- `test_string_lent_global_rebound_block` REFUSED→PASS — the iteration-39 note
  expected it to stay refused on the `$z = $g` multi-write alias; that alias
  never reaches this arm, because the callee's parameter is marked through its
  own call site and the append is on the block parameter.
- `test_scan_subject_yield_in_block` REFUSED→BUILDFAIL: `kept : Array(String) =
  [] of String; ... kept << w` where `w` is the scan match the method re-yields.
  The block's own append is right; pushing the yielded handle into an
  analyzer-typed `Array(String)` is the parked container-widening seam, so this
  is a next-seam exposure, not a wrong answer.

Full gate green: `agree=131 refuse=17 diverge=0`, inventory clean at 27 rows,
manifest ok for 9,159.

## Conclusion

Land it: +3 PASS (2,229 expected), 4 REFUSED released, 1 of which lands on its
next seam as a BUILDFAIL. Next adoption should read
**PASS 2,229 / DIFF 27 / EXITDIFF 2 / BUILDFAIL 84 / REFUSED 6,817**.
