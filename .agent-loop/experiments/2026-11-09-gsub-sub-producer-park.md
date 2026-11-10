# 2026-11-09 — the gsub/sub backref producer family: measured, reverted

Item: M3, iteration 841. Frontier item (2)/(3): model `gsub`/`sub` as backref
producers (which also gates `nmatch_sets_last_match`,
`match_globals_frame_local`, `match_frame_pre_post_restore`,
`sub_gsub_hash_any_values`). No source change landed: every spelling measured
either needs a second, larger rung or turns a REFUSED program into a wrong
answer.

## Measured CRuby semantics (4.0.9)

- A no-block `gsub`/`sub` records the backref: `gsub` the LAST match, `sub` the
  (only) match; a miss records nil. A BLOCK `gsub`/`sub` records the
  per-iteration match, so `$~`/`$1` inside the block are iteration-local.
- A Hash replacement replaces each match with `hash[match] || ""` — a key MISS
  replaces with the EMPTY STRING (`"hello".sub(/l+/, {"l"=>1})` is `"heo"`),
  and a nil value is "".
- A String PATTERN is a literal regexp: `"foo".gsub("o", h)` is `"f00"`.
- `String#match(str)` converts the String with `Regexp.new` (metacharacters
  stay ACTIVE: `"a.c".match(".")` is `"a"`); `Regexp#match(str)` takes the
  String as the SUBJECT.
- `!~` runs the same match as `=~` (records the backref) and answers its
  negation.
- Ruby's `$~` is per FRAME: a method's match never clobbers its caller's.

## What was tried and why it was reverted

1. **Reply `!~` through `SpLM.eq(...).nil?` and stop gating it.** Correct, but
   it unlocks only `test_poly_regexp_match_at`, which then fails to build on
   `String#match` with a String pattern on a POLY receiver (`re = t[:re]` is a
   `String | Regexp` union at run time), so it would be a bare
   REFUSED→BUILDFAIL exposure. Reverted.
2. **Wrap a no-block `gsub`/`sub` to record its last/first match.**
   `SpLM.last_of` scanning with the same pattern is right, but re-emitting the
   call through temporaries changed Crystal's overload resolution, and Crystal's
   own Hash-replacement semantics keep the matched text on a key MISS where Ruby
   replaces with "": `"hello".sub(/l+/, n)` stays `"hello"` in Crystal where
   Ruby answers `"heo"`. So `test_sub_gsub_hash_any_values` cannot pass on
   Crystal's `gsub`/`sub` at all; it needs a Ruby-faithful Hash-replacement
   helper (scan + replace + backref in one helper), which is a rung of its own.
3. **`String#match(String)` → `Regex.new(pat)`.** Correct for a String
   receiver, but a POLY receiver may be a Regexp at run time (where the same
   argument is the SUBJECT, not a pattern), so it needs a run-time kind
   dispatch; alone it turns `poly_regexp_match_at` into a build error.

## Conclusion

The gsub/sub producer family is three coordinated pieces: a Ruby-faithful
Hash-replacement helper (miss → ""), a run-time `match` dispatch for a
String-or-Regexp receiver, and a per-scope (frame-local) backref slot for the
caller/callee rule. Recorded as the frontier's next rung. Counts unchanged:
**PASS 1,758 / DIFF 32 / EXITDIFF 2 / BUILDFAIL 198 / REFUSED 7,169**. No
experiment note beyond this one; no source change.
