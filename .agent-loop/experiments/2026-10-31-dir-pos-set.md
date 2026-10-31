# Iteration 389: `Dir#pos = 0` rewinds and answers 0 (+1 PASS)

## Hypothesis

`test/issue_2968.rb` fails on `undefined method 'pos=' for Dir`. Ruby's
`Dir#pos = 0` rewinds the directory stream and answers 0; on a CLOSED Dir it
raises `IOError "closed directory"`. Crystal's Dir has `rewind` but no
pos/pos=/tell.

## Experiments

1. Probed Crystal: `Dir#responds_to?(:pos)` is false, `:rewind` is true, and
   `Dir#closed?` does not exist — so the closed check has to come from
   `rewind` raising.
2. Probed CRuby: `(d.pos = 0)` on an open dir answers `0`; on a closed one it
   raises `[IOError, "closed directory"]`.
3. The helper `sp_dir_pos_set(d, 0)` rewinds and answers `0_i64` (a bare `0` is
   Int32 and the declared Int64 return rejected it), mapping a rewind failure to
   the Ruby-named `IOError` subclass the IO#pid helper already emits. Only the
   literal `0` takes the arm: other positions are opaque in Ruby and not
   modelled.

## Result

`test/issue_2968.rb` is byte-identical to CRuby (`0`). Manifest delta is exactly
that one program BUILDFAIL→**PASS**. No regression, no new DIFF.

Full gate: `JOBS=12 bash scripts/crystal_agent_gate.sh` → GATE: green.

## Conclusion

`Dir#pos = 0` is Ruby's rewind, with Ruby's closed-directory error; other
positions stay unmodelled.

Expected at HEAD: PASS 1,264, DIFF 66, BUILDFAIL 288, REFUSED 6,319.
