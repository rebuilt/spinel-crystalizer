# 2026-11-02 — `Exception#message`/`to_s` answer Ruby's class-name fallback (no status change)

Iteration 514. Frontier: the `exception_message_nul` exposure (iteration 510),
blocked on Crystal's `Exception#message` being `String?` where Ruby's is a String.

## Measurement

    class E2 < StandardError; end
    raise E2              # Ruby: message "E2", to_s "E2"
                          # Crystal: message nil, to_s ""

So two things differ: Crystal's `message` is NILABLE (a caller's `.bytes`/`sub`
does not compile) and its empty-message rendering is `""` where Ruby answers the
CLASS NAME.

## Change

A read of `message`/`to_s` on a pure EXCEPTION receiver (and no program-defined
override) now emits

    (__m = (recv).message; __m.nil? || __m.empty?
       ? sp_ruby_class_name(recv) : __m)

— non-nil, and Ruby's class-name fallback for the message-less exception.

## Result

`test_exception_message_nul` builds past its first seam and stops on
`detailed_message` (a separate Ruby-3.2 method Crystal lacks). The change touches
**100 programs** (every program reading `e.message` on an exception), so all 100
were re-run through the corpus harness: 70 PASS, 9 DIFF, 21 BUILDFAIL, and the
only transitions against the adopted baseline are pre-existing gains from
iterations 488/493/501/507/510 (5 REFUSED→PASS, 1 BUILDFAIL→PASS) plus iteration
510's two REFUSED→BUILDFAIL exposures — **no PASS regression, no new DIFF**.

Gate green (`JOBS=12`: build, refusal gate, emission manifest regenerated with
those 100 rows, DIFF inventory, ledger agree=107 refuse=19 diverge=2).

Counts unchanged: **PASS 1,464**, DIFF **88** (2 rows owed), BUILDFAIL **320**,
REFUSED **7,285**.
