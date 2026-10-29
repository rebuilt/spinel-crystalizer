# 2026-10-29 — three rungs measured, none landable (Regexp constant, String#bytes)

No source change this iteration. Three candidates from the current frontier were
prototyped and measured; each is recorded here so the next attempt does not
re-derive it.

## 1. `Regexp` → `Regex` (the 27-program sole-obstacle bucket)

The family is dominated by `Regexp.new(...)` (the emitted program is refused at
the *constant*, so `Regexp.escape` on the same line is unreachable). Two exact
pieces were implemented and measured:

- `x.is_a?(Regexp)` → `x.is_a?(Regex)` (Ruby's Regexp is Crystal's Regex);
- `Regexp.escape(s)` → a CRuby-conformant `sp_regexp_escape` helper. Crystal's
  `Regex.escape` is NOT Ruby's: probed over printable ASCII, Ruby escapes
  `space # $ ( ) * + - . ? [ \ ] ^ { | }` plus `\n \t \r \f \v` (and leaves
  `/`, NUL and every byte >= 0x80 alone), while Crystal leaves a literal newline
  and `#` unescaped.

Measured over all 177 corpus programs mentioning `Regexp`: **no status change
and no emission change** — the programs that use either piece are refused
earlier (`Regexp.new`), so the arms are inert. Reverted (dead code).

The remaining question is `Regexp.new` itself: `Regex.new(pattern)` is the
direct translation, but the corpus's regexp tests are deliberately about
*Onigmo vs PCRE2* dialect edges (`\R`, `\cA`, `[[:bogus:]]`, linear-time
queries) and about `.options` (Ruby an Integer, Crystal an enum), so a blanket
remap needs per-method refusals before it can be honest.

## 2. `String#bytes` → Array(Int64)

Crystal's `String#bytes` answers `Array(UInt8)`; Ruby's answers Array of
Integer. Emitting `.bytes.map(&.to_i64)` is exact for printing, arithmetic and
folding (probed: `"hi".bytes.sum` 209 in both). Measured over all 149 programs
using `.bytes`: **no status change** (13 PASS before and after, same
BUILDFAIL/REFUSED split; `test_gc_str_arg_rooted` is refused earlier), while the
manifest churned ~15 already-passing programs. Reverted: churn without gain.

## 3. `Struct#to_h { |k, v| }`

The generated struct class has a blockless `to_h`; Crystal rejects a block
("not expected to be invoked with a block"). Ruby's block form builds a Hash
from the `[k, v]` arrays the block returns, so it needs a generated
block-taking overload per struct (member symbol + typed value) — a codegen
change in the Struct emitter, not a call arm. Left for a dedicated rung.

Expected counts unchanged: **PASS 1,083**, DIFF 70, BUILDFAIL 352, REFUSED
6,432.
