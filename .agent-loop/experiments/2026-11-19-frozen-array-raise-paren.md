# The frozen-array mutator's unclosed parenthesis (iteration 47, 2026-11-19)

## Hypothesis

`test/array_concat_frozen_misfit_fallback` is a BUILDFAIL whose only remaining
error is Crystal's `can't use variable name 'r' inside assignment to variable
'r'`, and the cause is the `cr_frz_static_array_mutator` arm
(`src/codegen_crystal.c:41584`): it emits `"("`, the argument sequence, and
`SpFrz.raise_frz(...)`, and never closes the group. Closing it makes the program
build and agree with CRuby.

## Measurement

Emit and build, at HEAD (the pre-fix binary):

```sh
bin/spinel --target crystal test/array_concat_frozen_misfit_fallback.rb \
  -S > /tmp/exp/fm/a.cr
crystal build --release -o /tmp/exp/fm/a.bin /tmp/exp/fm/a.cr
```

```
In /tmp/exp/fm/a.cr:1865:5
 1865 | p(r)
Error: can't use variable name 'r' inside assignment to variable 'r'
```

The two emitted sites (statement position and value position):

```crystal
  (ConcatFallbackSource.new(); concat_fallback_argument(); SpFrz.raise_frz(a, "…")
rescue _sp_rv0                     # <- the clause is absorbed into the open paren
...
  r = (ConcatFallbackSource.new(); concat_fallback_argument(); SpFrz.raise_frz(a, "…")
  p(r)                             # <- swallowed into the assignment's expression
```

So in STATEMENT position the unclosed paren silently absorbs the following
`rescue`, which is why the shape appeared to build; in VALUE position it pulls
the NEXT statement into the assignment. The sibling frozen-raise arms
(`slice!` at 30125, the String mutator at 33063) already spell
`(begin; …; end)` and close correctly — only this arm forgets.

Hand-patch (`)` after each of the two raise expressions), then build and run:

```sh
sed '/SpFrz\.raise_frz(a, /s/\.inspect}")$/.inspect}"))/' a.cr > b.cr
crystal build --release -o b.bin b.cr          # builds
./b.bin > got.out; ruby test/array_concat_frozen_misfit_fallback.rb > ref.out
diff -u ref.out got.out                        # IDENTICAL, both exit 0
```

Ruby's answer, reproduced exactly: `FrozenError` for both forms (the argument
effects run first, then the frozen check), and the events list is
`[:conversion, :argument]` both times.

## Which programs the fix can touch

The change is emission-only, so the emission manifest is the authority. Census
of the frozen-raise family over the 2,271 emitted programs:

```sh
tail -n +2 test/crystal_emission_manifest.txt | awk '$1!="-"{print $2".rb"}' \
  | sed 's#^test_#test/#'                       # 2,271 paths, all in the corpus list
# emit each, then:
grep -l 'SpFrz\.raise_frz(' em/*.cr             # 14 programs
grep -l 'SpFrz\.raise_frz([^,]*, "can.t modify frozen #{' *.cr   # 1 program
```

14 programs emit a frozen-raise site at all (the String arms most of them);
exactly ONE reaches the array arm's `sp_ruby_class_name` spelling — the target —
and it has exactly two sites. After the fix the manifest delta is exactly that
one row, so no other program's verdict can move.

## Validation

```sh
printf '%s\n' $(cat affected2.txt | sed 's#^test_#test/#; s#$#.rb#') \
  $(grep -lE '\.freeze' <2,271 emitted paths>) | sort -u > /tmp/subset.txt   # 45
bash scripts/crystal_corpus.sh /tmp/subset.txt /tmp/subset 8
```

45 programs, **45 PASS** — the target is the only transition relative to HEAD
(BUILDFAIL -> PASS); the 17 baseline-PASS programs in the subset all hold, and
the 28 rows the committed baseline still calls REFUSED are earlier iterations'
gains, unchanged by this step.

`bash scripts/crystal_agent_gate.sh`: GATE green — agree=126 refuse=16
diverge=0, inventory 32 rows clean, manifest ok.

## Conclusion

The hypothesis holds. One `buf_puts(b, ")")` in the arm closes the group; both
positions parse, the statement shape does not regress (its program is in the
validated subset and still PASSes), and the manifest moves by exactly one
program. Not attempted here: Ruby's frozen bit on a CONTAINER ELEMENT
(`xs = [+"a"]; xs[0].freeze; xs[0] << "x"`), which needs the run-time `SpFrz`
registry rather than the static `cr_recv_is_frozen_str*` proofs.
