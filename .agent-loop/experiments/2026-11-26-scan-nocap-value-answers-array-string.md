# 2026-11-26 — String#scan in value position, no-capture pattern (phase n114)

## Item

`test/map_bang_fresh_receiver` (a BUILDFAIL singleton off the iteration-84
rebuild of the M3 frontier). First error, re-emitted and rebuilt at HEAD
(`c02c986f8`), i.e. the standing "re-measure a BUILDFAIL row before treating it
as work" rule:

```
In a.cr:1967:25
 1967 | if sp_match_p(/\A\d/, s__bp46)
Error: expected argument #2 to 'sp_match_p' to be String,
       not (Array(String | Nil) | String)
```

## Hypothesis and diagnosis

The line is Ruby's `/\A\d/.match?(s)` inside a `map` block over
`"1.2.a".scan(/\d+|[a-z]+/i)`. The ANALYZER types the scan entry as a String —
which is Ruby's answer, because the pattern has NO capture group. The EMITTER,
however, spelled every value-position `scan` with `sp_scan_ruby`, whose declared
answer is `Array(SpScanEnt)` where `alias SpScanEnt = String | Array(String |
Nil)`: the union a pattern WITH captures needs. So the block parameter is that
union in Crystal while the emitter's static decision (a `String` subject for
`sp_match_p`) came from the analyzer. The union then has no `sp_match_p`
overload to land on.

`cr_scan_nocap_pattern()` already proves "this literal pattern has zero capture
groups" (it conservatively returns -1 for anything unmodelled), and the BLOCK
form of `scan` already uses it to pick `sp_scan_ruby_nocap` and yield a mutable
`SpStr` entry. The value form ignored the same proof.

## Discriminating experiment (hand-patched emitted .cr)

Hypothesis: typing the value form `Array(String)` when the no-capture proof
holds makes the program build and answer CRuby, and does not disturb the
program's `map!` (whose block answers `Int64 | String` against an
`Array(String)` receiver).

Patched `/tmp/exp/n114/a.cr` by hand: added

```crystal
def sp_scan_ruby_str(s : String, re : Regex) : Array(String)
  entries = [] of String
  s.scan(re) { |m| a = m.to_a
    entries << (a.size == 1 ? a[0].not_nil! : a[1..].join("")) }
  entries
end
```

and switched the two value-position calls to it. Result: `crystal build
--release` succeeds — Crystal's `Array(T)#map!` accepts a block answering a
wider type, so there is no second seam — and the binary is **byte-identical to
CRuby** (`[1, 2] / [1, "a"] / [1, 2, "a"] / ["2", "4"] / [3, 14] / ["A", "B"]`).
Conclusion: the fix belongs at the scan arm, not in the `sp_match_p` overload
set (adding an untyped `sp_match_p(re : Regex, subj)` there would have touched
the unconditional prelude — every emitted program — and only moved the union one
call further).

Because the proof holds, `m.to_a.size == 1` always, so the landed helper is the
simple `entries << m[0].not_nil!` (mirroring `sp_scan_ruby_nocap`'s shape) rather
than the join arm the patch used.

## Landed change

`src/codegen_crystal.c`: `nocap` is computed for both forms; a no-capture
pattern with a block keeps `sp_scan_ruby_nocap`, one with NO block now emits
`sp_scan_ruby_str`, a new gated (`uses_scan_str_val`) two-overload helper
answering `Array(String)` (`String` and `String`-pattern arms, the same overload
set `sp_scan_ruby` has, so a receiver that could not build before still cannot).

## Validation

Manifest delta is exactly 25 programs. All 25 were re-run through the corpus
harness (`bash scripts/crystal_corpus.sh /tmp/exp/n114/subset.txt
/tmp/exp/n114/subset 8`): **25 PASS**. Against the baseline that is 23 baselined
PASSes **held** and 2 BUILDFAIL→PASS (`test_map_bang_fresh_receiver`,
`test_array_fresh_frozen_push`) — **0 PASS regressions, 0 new DIFF, 0
exposures**.

Full gate green: refusal gate, manifest 2,423 emitted / 9,159, inventory 33 rows
clean, difference ledger agree=132 refuse=17 diverge=0.

HEAD expects **2,297 PASS / DIFF 33 / EXITDIFF 2 / BUILDFAIL 91 / REFUSED
6,736**.
