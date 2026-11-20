# 2026-11-20 — n9 census: the boxed builtin VALUE family (measured DEAD as framed)

Item (from `STATE.md` `## NEXT`): the BOXED BUILTIN VALUE family — an
`IO`/`Dir`/`StringIO`/`Random`/`MatchData`/`Method`-like object stored into a
boxed container or read back out of one — as the sibling of the boxed `IO`
value phase n8 landed. The rule was to census first: over
`test/boxed_*.rb` + `test/box_*.rb` + `test/builtin_arity_*.rb`, tally each
program's FIRST refusal reason and take the kind with the largest sole-obstacle
count.

## Hypothesis

Some builtin VALUE kind (Dir / StringIO / Random / MatchData / Method) is the
first obstacle of a sizeable group of programs, so one `sp_box` + `sp_box_send`
arm of n8's shape buys several PASSes.

## Commands

Unique dir `/tmp/opencode/i002-n9c` (the machine is NixOS: `#!/bin/bash` does not
exist, so run the worker as `bash worker.sh`, not `./worker.sh`).

```sh
ls test/boxed_*.rb test/box_*.rb test/builtin_arity_*.rb > list.txt   # 232
# per program: emit only, keep every refusal reason
SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal <f> -S >/dev/null 2> w/<b>.err; echo $? > w/<b>.rc
cat list.txt | xargs -P 24 -n1 bash one.sh          # 0.6 s
# first obstacle, per refused program
for f in w/*.err; do sed -n 's/^spinel: [^ ]*: //p' $f | head -1 | cut -c1-64; done \
  | sort | uniq -c | sort -rn
```

34 of the 232 programs emit (rc 0); 198 refuse. First obstacle, refused only:

```
38  an instance variable with a poly/unknown type              (parked ivar model)
22  a yielding method in a program with a call on a poly receiver (parked union dispatch)
14  catch mapping for 'NoMethodError'                          (do-not-re-measure)
 5  catch mapping for 'TypeError'                              (do-not-re-measure)
 4  poly array: the pushed element type has no Crystal type     (parked boxed container)
 3  method 'stat' is not available on this receiver             (n8's stated ceiling)
 3  method 'frozen?' is not available on this receiver
 2  the constant 'Float::NAN'                                   (n6, left refused)
 2  SplatNode / 2 pattern matching / 4 keyword-rest             (other rungs)
 2  a heterogeneous array whose element has no boxed representation (unknown)
```

No `Dir`, `StringIO`, `Random`, `MatchData` or `Method` boxed-VALUE refusal is
any program's first obstacle. The box refusal (`src/codegen_crystal.c:2342`,
"a heterogeneous array whose element has no boxed representation") appears
ANYWHERE in only 3 of the 232 programs, and only 2 have it first
(`boxed_cycle_count`, `boxed_each_with_index_items`); the third
(`boxed_hash_each_rest_param`) stops earlier on `the constant 'Enumerator'`.

## What those two actually need (so the size is not over-stated)

Both put a RANGE and a blockless ENUMERATOR into a heterogeneous literal:
`[(1..3), 0][0].cycle(2)`, `[("a".."b"), 0][0].each_with_index`,
`[[1,2].each, 0][0].each_with_index.to_a`, `[{k: 1}, 0][0].cycle(2)`, plus a
`class Wheel; def cycle(n)` stand-down and a `String`/`nil` receiver's
NoMethodError text. Landing them is at least three rungs — box a `Range`
element, box an `Enumerator` element, and a `sp_box_send` arm answering
`cycle(n)`/`each_with_index` on the boxed read — and each program needs ALL of
them to reach PASS. It is not the one-arm rung n8 was.

## The `frozen?` trio is not a dispatch gap either

`boxed_encoding_symbol_name`, `boxed_matchdata_string`,
`boxed_symbol_name_beside_user_name` all stop at `frozen?` on the ANSWER of a
builtin String-returning read (`Symbol#name`, `Encoding#name`,
`MatchData#string`), which reaches the catch-all `gone[]` table at
`src/codegen_crystal.c:14902-14909` (`respond_to?`/`freeze`/`frozen?`/`send`/
`public_send` on a poly receiver). A static `true` would be WRONG for
`MatchData#string`: the value is the SUBJECT, whose frozen bit is the subject's
(`"xAB!".match(/a/)` is not frozen on this oracle, `:sym.name` is). So the trio
is the frozen-bit/value model, not a name to add.

## Conclusion

n9 as framed is DEAD: no program's first obstacle is a boxed builtin VALUE kind,
and the only two programs whose sole obstacle is the box refusal need a multi-
rung boxed `Range` + `Enumerator` element plus a dispatch arm. Do not re-run
this census. If a future turn wants the box route, the honest first experiment
is to sweep `SPINEL_CRYSTAL_WHYS` corpus-wide and select the programs whose SOLE
obstacle is the box refusal and whose array elements are all of ONE kind (a
single Range literal) — that is the only shape a one-arm rung can close.
