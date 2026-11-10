# 2026-11-09 — `$1`..`$n` and `$&` / `` $` `` / `$'` / `$+` through the SpLM slot

Item: M3, iteration 835. Frontier item (2): the numbered/whole backrefs, sized
from the refusal frontier first: of the 23 corpus programs whose ONLY obstacles
are regexp-backref reasons, most also read the value through a gsub/sub/scan
block or a case/when, so the gate below decides them.

## Measured oracle (CRuby 4.0.9)

- `$1`..`$9` are the n-th group of the current frame's last match, nil when the
  group did not participate or no match ran (`regex_backref_oob_nil`).
- `$&` is the whole match, `` $` `` the pre-match, `$'` the post-match, and `$+`
  the LAST group that matched (named groups only when the pattern has any —
  Ruby's MatchData excludes unnamed groups then).
- All of them are per-FRAME; the emitter's SpLM slot is per-program, so a
  program that matches in one method and reads in another (or whose producers
  are gsub/sub/scan or `case ... when <Regexp>`) is refused rather than
  answered from a stale slot.

## Change

- The expression switch gains `NK_NumberedReferenceReadNode` (`SpLM.index(n)`)
  and `NK_BackReferenceReadNode` (`$&` → `index(0)`, `` $` `` → `pre`,
  `$'` → `post`, `$+` → `plus`); any other backref spelling keeps its refusal.
- `cr_scan_last_match` now also records these reads (so the producers are
  wrapped before they are emitted) and treats a `case ... when <Regexp>` and an
  explicit `re === x` as unmodelled backref producers: in such a program a
  backref read is refused by name. That gate was forced by measurement —
  `test_case_when_dynamic_regexp` turned REFUSED→DIFF when the reads were
  claimed without it.
- The gated SpLM module gains `pre`, `post` and `plus`.

## Result

Two REFUSED→**PASS**, byte-identical to CRuby: `test_back_ref` (all of `$&`,
`$1`, `` $` ``, `$'`, `$+` after `=~`) and `test_regex_backref_oob_nil`
(`$1`..`$4` with out-of-range nil and a cleared backref after a miss).
Manifest delta is 11 programs (the 2 new emits plus the SpLM-module re-emits);
all 11 re-ran PASS. The difference ledger's stale `expect_refuse` for `$&` is
now an `expect_agree` (`agree=109 refuse=18`). No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,753**, DIFF 32, EXITDIFF 2, BUILDFAIL 198, REFUSED
**7,174** (9,159 programs).
