# 2026-11-19 — a String literal bound to a promoted local is the mutable buffer

Item: the first slice of the immutable-String mutation family — the accumulator
`acc = ""; acc << line`, whose local the ANALYZER already promotes.

## Hypothesis

`cr_missing_method` (~14405) already allows the String mutators when
`cr_read_is_spstr` answers for the receiver, and a `+"a"` local is already
emitted as `x = SpStr.wrap("a")` + `sp_mut_shovel(x, "b")` and matches CRuby
byte-for-byte. So the only thing missing for `x = "a"; x << "b"` is the
local-WRITE promotion: the analyzer's `LocalVar.type` becomes `TY_STRBUF`
(src/analyze.c ~52306) while the READ node keeps `TY_STRING`, which is why the
receiver-typed refusal table calls the accumulator an immutable String.

## Discriminating probes (`/tmp/exp/strmut/`)

    bin/spinel --target crystal prog.rb -S > prog.cr
    crystal build --release -o prog.bin prog.cr
    ruby prog.rb > ref.out; ./prog.bin > got.out; diff -u ref.out got.out

| program | before | after | vs CRuby |
| --- | --- | --- | --- |
| `x = "a"; x << "b"; p x` | REFUSED | `x = SpStr.wrap("a")` | MATCH |
| `x = "a"; t = x; x << "b"; p t` | REFUSED | alias keeps the buffer | MATCH (`"ab"`) |
| `x = "a"; x.gsub!(/a/,"b"); p x` | REFUSED | promoted | MATCH (`"b"`) |
| `x = "a"; y = x; x << "b"; p x.frozen?` | REFUSED | REFUSED (handle demand) | — |
| `x = "a"; x << "b"; p x.equal?(x)` | REFUSED | REFUSED (`strbuf_box`) | — |
| `def f(y); y << "b"; end; s = "a"; f(s); p s` | REFUSED at `y << "b"` | not promoted (new arg rule) | see finding 3 |
| `x = +"a"; x << "b"; x.concat "c"` | emitted before | unchanged | MATCH |
| `# frozen_string_literal: false` + `x = "a"; x << "b"` | REFUSED | promoted | MATCH |

## Census (`.agent-loop/corpus/20261118-050146/logs`, 9,159 programs)

`crystal_obstacle_survey.sh`: 105 programs have
`method 'X' is not available on this receiver (Crystal's String is immutable and
has no <<; a Ruby append-in-place needs a mutable buffer)` as their FIRST
obstacle, 71 as their ONLY obstacle. Re-emitting every program whose emit log
mentions it (124) with the new binary:

* 2 now emit — `test/frozen_string_literal_default.rb`,
  `test/frozen_string_literal_per_file.rb` (both PASS, byte-identical);
* 72 still have the mutator as their sole obstacle. Their receiver shapes are
  never a literal-bound local: `@b << "!"` (ivar), `@values["name"] << "!"` and
  `a1[0] << "1"` (container element), `str << "line"` (method parameter),
  `e << "."` (block parameter), `result << "!"` (local bound from a call). Those
  are the parked mutable-String VALUE-model rungs, not this arm.

So the literal-binding slice is exactly two programs wide today; the 71-program
bucket is a value-model rung, and this note is the map of its shapes.

## Findings

1. The oracle matters and is settled: `crystal_corpus.sh` runs plain
   `$RUBY "$f"` (no `--enable-frozen-string-literal`), so a literal is mutable
   there — the same policy iteration 815 landed for `String#clear`. The two
   programs this slice newly emits carry no pragma, so `cr_node_file_freezes_lits`
   lets them through; a file WITH the pragma is refused by the arm (CRuby honours
   a pragma inside the file it runs, so there the literal really is frozen).
   `test/frozen_string_literal_default.rb`'s `.expected` pins the C backend's
   always-frozen answer; the corpus ledger does not read `.expected`, it compares
   with live CRuby, which the emitted program matches.
2. `SpStr` is a Crystal `class`, so `t = s` aliases the buffer and Ruby's
   shared-mutation answer comes out right for free.
3. PRE-EXISTING divergence, not introduced here: `def f(x); x << "b"; end`
   widens its parameter to `String | SpStr` (existing machinery) but a plain
   String literal argument is passed unchanged, so the program answers `"a"`
   where CRuby answers `"ab"`. The write arm is unchanged for it at HEAD (the
   manifest hash is identical), so this is the parked byref-parameter model,
   now with a reproducer. The new argument-escape rule keeps this arm from
   being the thing that answers silently wrong: a promoted local handed to a
   program-defined method is not promoted at all.
4. The rejection ledger pinned the very case this slice supports
   (`expect_refuse … 's = "a"; s << "b"'`). Retired, the pin moved to the shape
   that still refuses (`s = "a"; [s][0] << "b"`, the container element), and the
   new behaviour is pinned the other way with an `expect_agree
   string_literal_mutable_local` ledger row (alias + two appends + `puts`).

## Result

Manifest delta exactly 3 programs (`test_frozen_string_literal_default`
`-` -> `754bd7572f`, `test_frozen_string_literal_per_file` `-` -> `993202387c`,
`test_issue_3339_zero_arg_string_mutators` `58e1c72b93` -> `9e87b5e330`), 2,273
emitted / 9,159. A 3-program `crystal_corpus.sh` run: 3 PASS (2 REFUSED->PASS,
1 PASS held). Gate green: agree=127 refuse=16 diverge=0, inventory 32 rows
clean. No new DIFF, no PASS regression.
