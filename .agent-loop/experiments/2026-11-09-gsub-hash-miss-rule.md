# 2026-11-09 — `gsub`/`sub` with a Hash replacement: Ruby's key-miss rule

Item: M3, iteration 842. Frontier item (2): the first piece of the gsub/sub
producer family that iteration 841 measured and parked.

## Measured oracle (CRuby 4.0.9)

- A Hash replacement substitutes `hash[match] || ""`: a key MISS is the EMPTY
  string and a nil value is "" (`"hello".sub(/l+/, {"l"=>1})` is `"heo"`).
- A String pattern is a literal regexp (`"foo".gsub("o", h)` is `"f00"`).
- `gsub` records its LAST match in `$~`, `sub` its match; a miss records nil.
- The in-place `gsub!`/`sub!` do the same and mutate the receiver.
- Crystal's own Hash replacement KEEPS the matched text on a miss (measured:
  `"hello".sub(/l+/, {"l"=>1})` stays `"hello"`), so the call cannot ride
  Crystal's overload.

## Change

- A gated `sp_gsub_hash(s, pat, h, sub_only : Bool)` scans the matches with
  Ruby's rule (a String pattern becomes `Regex.new(Regex.escape(pat))`), appends
  the unmatched runs, substitutes `h[match]?` or "" on a miss/nil, and records
  the last (gsub) or first (sub) match in the SpLM slot.
- The emitter routes a no-block `gsub`/`sub` on a definite String with a
  String-keyed Hash replacement through it, and the in-place forms on a local
  receiver through it too (a mutable SpStr is written back with `replace`, a
  plain String local is rebound); the SpStr mutator arm excludes the
  Hash-replacement shape so it reaches this arm.
- `cr_scan_last_match` treats only the shapes this arm records as modelled; a
  block gsub/sub, a String replacement or a non-String receiver still keeps the
  named refusal.

## Result

`test_sub_gsub_hash_any_values` REFUSED→**PASS**, byte-identical to CRuby
(all 17 lines, including the key-miss `"hello".sub(/l+/, n)` → `"heo"` and the
`p "hello".gsub("l", h), $~ && $~[0]` line). Manifest delta is 2 programs;
`test_regexp_sub_gsub_realloc` (already PASS) re-emitted through the helper and
still PASSes. No PASS regression, no new DIFF.

Counts at HEAD: PASS **1,759**, DIFF 32, EXITDIFF 2, BUILDFAIL 198, REFUSED
**7,168** (9,159 programs).
