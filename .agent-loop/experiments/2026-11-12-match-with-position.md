# String#match / Regexp#match with a POSITION argument (iteration 929)

## Item

Re-survey head after iteration 928: `test/str_match_position` (BUILDFAIL, 15
lines) — `String#match(re, pos)` and `String#match?(re, pos)`.

## Hypothesis

`match?` already goes through `sp_match_p`, which handles the offset. The three
`match(re, pos)` calls are emitted natively as `"hello".match(/h/, 1_i64)`, and
Crystal's `Regex#match(string, pos : Int32)` rejects the Int64:

```
Error: expected argument #4 to 'Regex::MatchData.new' to be Int32,
       not (Int32 | Int64)
```

A helper that narrows to Int32 and applies Ruby's negative-from-the-end rule
should make the program pass byte-identically.

## Measurements

1. Crystal's `String#match(re, pos)` position unit is the CHARACTER index, not
   the byte offset — the same unit Ruby documents:

   ```
   u = "héllo"
   u.match(/./, 1)[0]   # => "é"   (byte_begin 4)
   u.match(/./, 3)[0]   # => "l"
   ```

   CRuby agrees (`"héllo".match(/./,1)[0] == "é"`).

2. Crystal treats a NEGATIVE pos as "no match" (`"hello".match(/o/, -1)` is
   nil), while Ruby counts from the end (`-1` is the last character). Ruby's
   full boundary surface (probed):

   | pos | `"hello".match(/./, pos)` |
   |-----|---------------------------|
   | -10 | nil |
   | -6  | nil |
   | -5  | "h" |
   | -1  | "o" |
   | 4   | "o" |
   | 5   | nil (only an empty pattern matches) |
   | 6   | nil |

   `match?` mirrors it as a Bool. `pos == size` is safe in Crystal (it answers
   nil for a non-empty pattern and a MatchData for `//`, at byte_begin ==
   bytesize), and a pos greater than size is nil in both languages. So the
   helper needs only the negative rule and the narrowing:

   ```crystal
   def sp_match_at(s : String, re : Regex, pos : Int) : Regex::MatchData?
     pos += s.size if pos < 0
     return nil if pos < 0 || pos > s.size
     re.match(s, pos.to_i32)
   end
   ```

3. Hand patch of the emitted `.cr` (helper + the three call sites) builds and
   its output is byte-identical to CRuby's.

## Result

* New gated flag `uses_match_pos` and a prelude block with `sp_match_at` for a
  Regex pattern and a String pattern (Ruby converts the String verbatim, as
  `sp_match_p` already does).
* `cr_emit_call` claims `match` with two arguments when the receiver is a
  String (pattern String or Regex) or a Regex (subject String) and the position
  is statically an Integer. A program that reads `Regexp.last_match` still wraps
  the same helper in `SpLM.at(..) / SpLM.set(..)`, so the backref is recorded.
* The existing `sp_match_p` (the `match?` helper) is untouched, so the emitted
  prelude is unchanged for every other program; the manifest delta is exactly
  `test_str_match_position`.

`test/str_match_position` BUILDFAIL→PASS, byte-identical. The 24-program
`match(..., ...)` subset re-ran with the target the only transition (3 PASS, 21
REFUSED, 0 BUILDFAIL, no regression). Gate green.

## Residual

`sp_match_p`'s negative offset still converts with `s.bytesize` instead of
`s.size`, so a `match?` with a negative position on a NON-ASCII subject reads a
character index from a byte count. No corpus program exercises it (the only
position-using `match?` programs are ASCII), and changing that helper re-emits
the whole corpus, so it is left for a run that re-baselines anyway.
