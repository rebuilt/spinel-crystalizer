# 2026-11-09 — `Regexp.last_match` through a per-program backref slot

Item: M3, iteration 831. Frontier item (2): `Regexp.last_match` / `$~`
tracking. Sized first: of the ten corpus programs that mention
`Regexp.last_match`, three are refused on that call ALONE
(`test_regexp_last_match_capture`, `test_last_match_named_group`,
`test_matchdata_match_by_name`); the rest also need `$~`/`$1`/`$&` or other
unrelated rungs.

## Measured oracle (CRuby 4.0.9)

- `Regexp.last_match` reads the current frame's backref → the whole MatchData,
  or nil when no match ran in that frame.
- `Regexp.last_match(n)` → the n-th group's String, nil when out of range or
  non-participating; `Regexp.last_match("name")` / `(:name)` → the named group,
  nil when non-participating, `IndexError: undefined group name reference: X`
  for a name the pattern does not have.
- The producers `=~` and `match` record the match; a miss records nil.

## Crystal findings

- Crystal's `$~` exists but is a frame-local special variable that RAISES
  (`NilAssertionError`) when no match is defined and cannot be read from another
  frame, so it cannot answer `Regexp.last_match` (nil on no match).
- Crystal has no user global variables at all ("global variables are not
  supported"), so the slot is a `module SpLM` class variable.
- `Regex::MatchData#[]?` returns nil for a non-participating group and nil for
  an unknown name, while Ruby raises IndexError for an unknown name; the emitted
  `sp_md_name` helper (already present for `MatchData#[]`) raises the exact Ruby
  text.
- `MatchData#match(name)` and `#match_length(name)` are Ruby 3.2+ methods
  Crystal lacks. Measured: `match` is the group's String (nil when
  non-participating), `match_length` is the CHARACTER length (1 for `"é"`, not
  the 2 bytes), and an unknown name raises the same IndexError text.

## Change

- `cr_scan_last_match` sets `uses_last_match` when the program calls
  `Regexp.last_match`; the gated `module SpLM` prelude then carries
  `@@m : Regex::MatchData?` with `get`/`set`/`eq`/`index`/`name` (the name form
  raises Ruby's IndexError for an unknown name).
- `=~` and `match` on a String/StrBuf/Regex pair (the shapes Crystal already
  answers as MatchData) record into `SpLM` when `uses_last_match`; a user method
  of the name keeps its path.
- The `Regexp.last_match` arm answers `SpLM.get` (0 args), `SpLM.index(arg)` for
  an Integer and `SpLM.name(arg)` for a String/Symbol.
- `MatchData#match(name)` / `#match_length(name)` (String or Symbol) route
  through `sp_md_name` (and `.try(&.size)` for the length).

## Result

All 3 programs REFUSED→**PASS**, byte-identical to CRuby (all of
`test_matchdata_match_by_name`'s nine lines, including `match_length`).
`test_regexp_last_match_capture` and `test_last_match_named_group` pass
directly. Manifest delta is exactly those 3 programs (1976 → 1979 emitted,
7183 → 7180 refused); a 3-program corpus subset reports 3 PASS. No PASS
regression, no new DIFF.

Counts at HEAD: PASS **1,747**, DIFF 32, EXITDIFF 2, BUILDFAIL 198, REFUSED
**7,180** (9,159 programs).
