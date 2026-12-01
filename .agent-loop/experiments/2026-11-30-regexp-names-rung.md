# n144 — `Regexp#names` / `Regexp#named_captures` + Ruby's named-group capture space

Date: 2026-11-30
Phase: n144
Status: landed

## Frontier item

`MatchData#names` / `Regexp#names`, four programs the handoff named:
`test/regexp_group_name_validation`, `test/regexp_named_disables_numbered`,
`test/regexp_names_meta`, `test/regexp_repeated_group_name`.

## Measurement (at HEAD `9f8382289`, clean tree)

`SPINEL_CRYSTAL_WHYS=1 bin/spinel --target crystal test/<p>.rb -S` reports ONE
reason on every one of the four: `method 'names' is not available on this
receiver (Crystal exposes named captures lazily, not as a name list)` — the
`{ TY_REGEX, "names", ... }` row of `cr_missing_method`.

But the refusal hid further seams (the handoff's warning was right). Built each
target by hand-patching only the `names` calls out of `-S` output and diffing
against `ruby <test>.rb`:

- **test_names_meta / test_repeated_group_name**: only
  `Regexp#named_captures` (Crystal's `Regex` has none; `Regex::MatchData` does)
  and `Regexp#names` are missing. With this probe kit appended, both programs
  are byte-identical to CRuby 4.0.9:
  ```crystal
  class Regex
    def names : Array(String)
      tbl = name_table
      return [] of String if tbl.empty?
      out = [] of String
      tbl.keys.sort.each do |i|
        n = tbl[i]
        out << n unless out.includes?(n)
      end
      out
    end
    def named_captures : Hash(String, Array(Int32))
      tbl = name_table
      h = {} of String => Array(Int32)
      tbl.keys.sort.each do |i|
        n = tbl[i]
        (h[n] ||= [] of Int32) << i
      end
      h
    end
  end
  ```
  `Regex` is a Crystal **class** (`struct Regex` is rejected: "Regex is not a
  struct, it's a class"); `name_table` is public and returns
  `Hash(Int32, String)` keyed by Crystal's group index (its insertion order is
  NOT group order: `/(?<a>x)(?<b>y)(?<a>z)/.name_table` prints
  `{1 => "a", 3 => "a", 2 => "b"}`, so the keys are sorted).

- **test_named_disables_numbered**: `MatchData#names` already translates (the
  existing arm emits `.named_captures.keys`), but CRuby 4.0's NAMED-GROUP INDEX
  SPACE differs from Crystal's:
  ```
  ruby -e 'm="a1".match(/(?<l>[a-z])(\d)/); p [m.captures, m.to_a, m.size]'
  # => [["a"], ["a1", "a"], 2]        (the unnamed (\d) is not a capture at all)
  crystal:  ["1"], ["a1","a","1"], 3  (Crystal's `captures` skips NAMED groups!)
  ```
  Probed surface (`/x|y/`-style shapes included): when a pattern names ANY group,
  Ruby numbers ONLY the named groups in group order with duplicates as separate
  steps; unnamed groups vanish from `captures`/`to_a`/`size`/`[]`/`$~`. A
  pattern with no names keeps the ordinary space. Helpers appended to the
  MatchData reopen made the program byte-identical:
  ```crystal
  struct Regex::MatchData
    private def sp_rb_named_index : Array(Int32)
      regex.name_table.keys.sort
    end
    def sp_rb_captures : Array(String | Nil)
      idx = sp_rb_named_index
      return captures if idx.empty?
      out = [] of String | Nil
      idx.each { |g| out << self[g]? }
      out
    end
    def sp_rb_to_a : Array(String | Nil)
      idx = sp_rb_named_index
      return to_a if idx.empty?
      out = [self[0]?] of String | Nil
      idx.each { |g| out << self[g]? }
      out
    end
    def sp_rb_size : Int32
      idx = sp_rb_named_index
      idx.empty? ? size : 1 + idx.size
    end
  end
  ```
  The existing `SpLM.size` (for `$~.size`) already applies the same rule.
  `m[i]` on a named pattern remains Crystal's space (recorded residual: the
  corpus programs here only ask `m[1]`, which coincides because the named group
  is group 1; negative index and Range slicing stay the pre-existing latent
  divergence).

- **test_group_name_validation**: the `names` line is the last one, but six
  earlier lines still diverge: CRuby accepts group names PCRE2 cannot spell
  (`(?<)>x)`, `(?<a-b>x)`, `(?<a b>x)`) and reads `\k<1>` / `\k<-1>` as NUMBERED
  backreferences, while `Regex.new` rejects them (`ArgumentError`). The
  regexp-LITERAL path already sanitizes exactly these (`cr_re_put_sanitized_name`
  / `cr_re_name_ok`), and `sp_md_sanitize` maps name lookups the same way; the
  `Regexp.new` STRING-literal path lacked the pass. Hand-patching the emitted
  patterns to `(?<_>x)\\k<_>`, `(?<a_b>x)`, `(x)\\1`, `(x)\\g{-1}` makes the
  whole program byte-identical to CRuby 4.0.9 (probed in Crystal:
  `\1` and `\g{-1}` are accepted, `\g{1}` too).

## Conclusion

One coherent rung, four measured pieces: `Regexp#names`,
`Regexp#named_captures`, the named-group capture space on
`MatchData#captures`/`#to_a`/`#size`/`#length`, and the name/numeric-backref
sanitizer on the `Regexp.new` string-literal path. Expected: 4 REFUSED→PASS,
0 regressions, no new DIFF.

Residuals recorded: `MatchData#[]` integer/negative/Range indexing stays
Crystal's group space on a named pattern (pre-existing latent divergence; no
corpus program exercises a mismatch); a `Regexp.new` pattern with a punctuated
group name answers the SANITIZED name from `Regexp#names`/`#named_captures`
(same as the existing literal-pattern behaviour).
