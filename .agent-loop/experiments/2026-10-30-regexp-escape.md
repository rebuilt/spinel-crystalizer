# `Regexp.escape` (iteration 318) -- validated, not landed

## Hypothesis

With `Regexp.new` now translating (iteration 317), the `Regex.escape` gap shows
up: CRuby's `Regexp.escape` escapes `#` and the whitespace controls
(`\t \n \v \f \r` as two-character sequences) in addition to the metacharacters,
while Crystal's `Regex.escape` leaves them literal.

## Probe

Char-by-char over the ASCII range, CRuby escapes exactly:

```
\t \n \v \f \r   space   # $ ( ) * + - . ? [ \ ] ^ { | }
```

A helper built on `String.build`/`each_char` with that set (and no escaping for
any other character, multibyte included) matches CRuby on the probe
(`"a b#c\nd-e/f\\g^$.*+?()[]{}|"`, `"héllo#x"`, `"#"`, `"\n"`).

## Result

The arm has no corpus effect. Its only reachable program,
`test_poly_local_is_a_string_narrow_in_tail_if`, passes a `String | Nil` (the
helper takes `String?` and raises Ruby's TypeError for nil), builds, prints its
one `match` line and then dies at an unrelated `not_nil!` in its tail — so the
status becomes REFUSED→EXITDIFF, which is worse than the refusal. Reverted; the
escaper is correct but awaits a program whose tail does not diverge.

Also checked: `Regexp.last_match` (8 uses in the bucket) cannot be mapped —
`$~` itself is a named refusal (the MatchData global has no Crystal form).

## State

No source change; the tree is byte-identical to `7fb9ab641` and the counts hold
at **PASS 1,218**, DIFF 64, BUILDFAIL 350, REFUSED 6,305.
