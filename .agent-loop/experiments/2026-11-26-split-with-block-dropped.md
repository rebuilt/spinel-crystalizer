# 2026-11-26 — `split` with a block drops the block (phase n124)

## The divergence

Ruby's `String#split` takes a block: it yields each piece **and answers the
ORIGINAL string** (the receiver), never the array. The emitter translated the
call and dropped the block entirely:

```sh
$ cat /tmp/exp/splitblk/p1.rb
s = "a,b,c"
r = s.split(/,/) { |f| puts "got #{f}" }
p r
p r.class
$ ruby --enable-frozen-string-literal /tmp/exp/splitblk/p1.rb   # and plain ruby
got a
got b
got c
"a,b,c"
String
$ bin/spinel --target crystal /tmp/exp/splitblk/p1.rb -S | grep split
r = sp_regex_split(s, /,/)          # no block, and the answer is the ARRAY
```

CRuby runs the block three times and answers the receiver; the emitted program
runs it zero times and answers `["a", "b", "c"]`.  Silent: the program builds and
prints a different answer.  This is the latent-divergence item the n119/n121
turns kept queueing.

Two arms reach the drop, both on a **Regexp** separator: the definite
`TY_STRING` subject (`sp_regex_split`) and the union / `SpStr` subject (the
`case` whose `else` raises `NoMethodError`).  The String-separator and
whitespace arms already pass the block through (n121).

A literal-argument `sp_ruby_split(s, ",", …)` with a block keeps its refusal:
the block-passing spelling is only added to the helper when a program reaches
that shape (measured below — none does).

## The rung

Ruby yields the pieces and answers the receiver, so the block form emits the
same shape iteration 121 introduced for the String-separator no-limit arm —
bind the subject once, run the pieces through the block, answer the subject:

```crystal
__spsb0 = s                       # the subject, evaluated once
__spsb0.split(/,/).each { |f| puts "got #{f}" }   # Crystal splits, the block runs
__spsb0                           # Ruby's answer: the receiver
```

The same `__spsbN` local already carries a `String | SpStr` subject's mutable
handle, so a block that mutates its parameter keeps working, and the pieces are
the same pieces Crystal's own `split` yields.  The gate is exactly the one n121 uses: `block >= 0` and no `break` anywhere in
the block (Ruby answers a `break` value); the non-block emission is untouched,
and for the union arm the `case` gains one pair of parentheses only when a block
is present, so every no-block program re-emits byte-identically.

## Measurement

- `bash scripts/crystal_emission_manifest.sh generate` — the delta names the
  programs whose emission changed (recorded below once the gate has run).
- The split family re-run through the corpus harness (`test/*split*.rb` plus the
  programs that use a split block) — PASS/DIFF/BUILDFAIL/REFUSED counts against
  the committed baseline, in the phase entry.

## Result (landed as phase n124)

Both regexp-separator arms now take the shape; the probe prints CRuby's answer
byte-identically (`got a/b/c`, `"a,b,c"`, `String`), as does the wider probe with
a limit (`split(/,/, 2) { }`), the union receiver (`[s, 7][0].split(/,/) { }`,
whose `case` is wrapped once so the pieces can be walked), and the
NoMethodError path for a non-String union member.

- `bash scripts/crystal_emission_manifest.sh generate` — **delta of ZERO rows**:
  no corpus program splits on a regexp with a block. The 38 split-named corpus
  programs re-ran through the corpus harness: 22 PASS / 16 REFUSED, exactly the
  committed baseline, no move.
- The rung is pinned by a new `expect_agree "split_block_answers_receiver"` case
  in `scripts/crystal_difference_test.sh` (definite receiver with and without a
  limit, plus the union receiver; needles `__spsb`, `.each`), so the drop cannot
  come back silently.
- A block that can `break` keeps today's array spelling — Ruby answers the break
  value there and neither spelling names it. That is unchanged, not new debt
  introduced here.

## Measured residual (not this phase)

A `split` whose SEPARATOR VALUE is not a definite String — `sep = [",", 1][0]`
or even `sep = [",", nil][0]`, with `u = [s, 7][0]` and
`u.split(sep) { |f| … }` — leaves the special arms entirely (both probes emit the
plain path, not the `sp_ruby_split` `case`) and forwards to Crystal
(`r = u.split(sep) do |f| … end`), which yields the fields
correctly but answers **nil** where Ruby answers the receiver:

```
$ ruby p7.rb; ./p7.bin     # fields agree, the answer does not
 d a / d b / d c / "a,b,c"     vs     d a / d b / d c / nil
```

Its correct translation is not just the receiver: a non-String separator raises
Ruby's `TypeError` (a `String`-or-nil separator does not), so the shape belongs
with the parked coercion/union-member dispatch model rather than to this rung.
