# 2026-11-25 — the `while (l = ARGF.gets)` predicate binding (iteration 57)

Item: `test/argf_line_with_nul.rb` was refused with the single obstacle
`unsupported in value position: LocalVariableWriteNode` (line 3).

## Hypothesis

Ruby's `while v = <expr>` tests the ASSIGNED value, so a nil read ends the loop
instead of raising; Crystal reads the same shape as an expression. If the
binding is admitted as the loop's predicate value and the value is emitted
nil-tolerantly, the program translates. The iteration-89 note claimed the shape
"is not a plain expression Crystal narrows the same way", which needed a probe.

## Probes (`/tmp/exp/lvb`, `crystal build --release`)

1. *Plain binding.* `while ((l = ARGF.gets(chomp: false)))` — builds, and the
   body's `l.includes?("\0")` type checks: Crystal narrows the local inside the
   loop, no pre-declaration needed. The hypothesis holds for the shape.
2. *Nil assigned to the local.* Declaring `l = nil` before the loop and binding
   it to the nilable value leaves `l : String | Nil` in the body:
   `undefined method 'includes?' for Nil` (and `.not_nil!` on the *argument* of
   `includes?`, not the receiver, when the call was emitted under the old
   non-nil tolerance). So the pre-declaration route is a dead end: the local must
   take the value the loop is running on, never the ending nil.
3. *Temp + narrow + assign.*
   `while ((__t = ARGF.gets(); !__t.nil? && (l = __t)))` builds and answers
   CRuby's numbers byte-for-byte for the `chomp: false` reading of the same
   input (`ab\0cd\nxyz\n`). This is the form the emitter now writes; the value is
   still evaluated before the assignment, as Ruby does.
4. *Read outside the loop.* Adding `p(l)` after the loop to the same file:
   `Error: you've found a bug in the Crystal compiler` (type visitor). So the
   gate requires every read of the local to sit inside the loop —
   `cr_local_reads_under`, walked over the node table's
   `LocalVariableReadNode`s with the emitter's parent map. A program that reads
   the local after the loop keeps the named refusal.
5. *`until`.* Left refused: its body runs while the value is FALSEY, which for
   `x = gets` is the nil itself, so the temp form would never enter the body.

## Result

`while ((l = ARGF.gets()))` is emitted for the target; the program builds, and
the corpus run (CRuby and the binary both with `/dev/null` stdin) is
byte-identical: **REFUSED → PASS** (`crystal_corpus.sh` over the one-program
subset reports PASS). The emission-manifest delta is exactly that one program
(2,383 → 2,384 emitted, 6,776 → 6,775 refused).

## Latent divergence found, deliberately NOT touched

The emitted `gets` arm for ARGF/STDIN/a bare `gets` writes `.gets().not_nil!`:
Crystal's `gets` **chomps** the line terminator, Ruby's answers the whole line.
The target only prints `l.size()`/`l[-3,3]`, and the corpus feeds `/dev/null`, so
neither the corpus nor the target's `.expected` can see it. Measured: CRuby
answers `[6, 1, "cd\n"]` where the chomping build answers `[5, 1, "\u0000cd"]`;
with `chomp: false` the emitted program answers CRuby exactly. Fixing it is a
separate rung (`IO#gets`/`String#chomp` behaviour: `chomp` removes a trailing
`\r\n` or one terminator, not every one, and `ARGF.gets` answers nil at EOF), and
it must not be folded into this step because the `not_nil!` the fix removes is
what keeps several other programs typed. Recorded here and in `## NEXT`.
