# 2026-11-08 — Process::Tms CPU-time readers on a String raise Ruby's NoMethodError

Iteration 817's residual exposure (`test_boxed_tms_times`, REFUSED→BUILDFAIL at
iteration 814). Corpus run `20261107-191646` reports it as one of the 206
BUILDFAIL rows:

```
Error: undefined method 'utime' for String
```

## Hypothesis

The program is:

```ruby
t = Process.times
x = [t, 0][0]
p [x.utime, x.stime, x.cutime, x.cstime].map(&:class)
...
p (["s", 0][0].utime rescue $!.message)
```

The only failing site is the last line: `["s", 0][0]` is a mixed-array literal
read whose selected element is a String, so the index emitter already spells it
`["s", 0_i64][0_i64].as(String)` — a definite String receiver. Ruby raises
`NoMethodError: undefined method 'utime' for an instance of String`, which the
modifier `rescue` catches and prints. The earlier `x` reads are not a union at
all: the constant-index fold of `[t, 0][0]` selects `t`, so the emitted program
spells `x = t` and those calls are native `Process::Tms` reads.

So the whole rung is one arm: a zero-argument `utime`/`stime`/`cutime`/`cstime`
call whose receiver reads as a String emits Ruby's raise.

## Commands

Hand-patch of the emitted program (the cheapest discriminating experiment):

```sh
bin/spinel --target crystal test/boxed_tms_times.rb -S > p.cr
# replace the one failing call with the raise
crystal build --release -o p.bin p.cr
ruby test/boxed_tms_times.rb > ref.out; ./p.bin > got.out; diff -u ref.out got.out
```

Result: byte-identical (`AGREES`), so the raise is the only missing piece.

Measured CRuby 4.0.6 message text:

```
$ ruby -e 'p (["s",0][0].utime rescue $!.message)'
"undefined method 'utime' for an instance of String"
```

## Change

`cr_recv_reads_string` (new, beside `cr_value_emitted_string`) accepts a
receiver the analyzer calls a literal union but the index emitter narrowed with
`.as(String)`. The arm at the end of `cr_emit_call_special` emits
`(raise NoMethodError.new("undefined method '<name>' for an instance of String"))`
for the four `Process::Tms` readers on such a receiver, gated on
`!cr_any_method_named(g, name)` so a program-defined method of the name keeps
its path. A definite `Process::Tms` receiver is untouched.

## Result

`test_boxed_tms_times` BUILDFAIL→PASS, byte-identical to CRuby. Manifest delta
is exactly that one program (all 12 other corpus programs mentioning
`utime`/`stime`/`cutime`/`cstime` emit unchanged; checked individually). No PASS
regression, no new DIFF.

## Conclusion

The remaining `boxed_tms_times` seam was purely the error path of a narrowed
String receiver, not a `Process::Tms` boxing model.
