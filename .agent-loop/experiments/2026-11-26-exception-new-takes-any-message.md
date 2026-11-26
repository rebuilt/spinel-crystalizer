# n126 — `Exception.new` takes ANY object; its message is that object's `to_s`

Date: 2026-11-26 (iteration 100 of the loop)
Item: M3 frontier — a live BUILDFAIL singleton, a SPELLING gap (the emitted
constructor's signature is too narrow), not a value-model gap.

## The live row

Re-screened the 84 BUILDFAIL rows at HEAD (`/tmp/screen99` from iteration 99 is
the same HEAD, `97ff21f22`, and the binary postdates the commit — verified by
mtime; its survey: one 2-program `Hash#[]=` SpStr pair, 82 singletons).
Read the whole program before sizing it, as the handoff says. Chosen:

```
test/exception_bare_new_in_class_method.rb
  expected argument #1 to 'Plain.new' to be (String | Nil), not Symbol
```

The program is `class Plain < StandardError` with `def self.sym = new(:oops)`
and `def self.num = new(42)`. The emitter synthesizes no constructor for a
class with no ivars, so `new(:oops)` lands on Crystal's
`Exception.new(message : String | ::Nil = nil, cause : Exception | ::Nil = nil)`
— a build error.

**Second seam, found by hand-patching (the survey's first error understated,
again):** after `new(:oops)` → `new(:oops.to_s)`, the build moves to
`wrong number of arguments for 'WithIvar.new' (given 1, expected 0)` —
`WithIvar < StandardError` has `attr_accessor :code`, so `synth_init` emits
`def initialize; @code = nil; end`, which SHADOWS the message constructor.
Ruby's `WithIvar.new("m")` is fine. So the fix is the CONSTRUCTOR, at the class,
for both shapes — one gate, two emissions.

## What CRuby answers (probed, ruby 4.0.9, /tmp/exc_probe.rb)

```
Exception.new(:oops).message  -> "oops"        Exception.new(42).message -> "42"
Exception.new([1, 2]).message -> "[1, 2]"      Exception.new(:oops).to_s -> "oops"
Exception.new(nil).message    -> "Exception"   Exception.new.message     -> "Exception"
Exception.new(:oops).inspect  -> "#<Exception: oops>"
Plain.new(:sym).message.class -> String
raise Plain.new(:boom) → e.message "boom"
Exception.new(:oops).cause    -> nil
```

So: the message is the argument's `to_s`, and a NIL (or absent) argument keeps
the class-name fallback — which the class's emitted `to_s(io)` (phase 547)
already renders from `@message` being nil. Rendering the object with `to_s` and
storing that in `@message` reproduces every row above.

## Discriminating experiment (Crystal side)

`/tmp/exc/q.cr`: a user exception class with an untyped `message = nil`
constructor, built with `crystal build --release` on the harness's own compiler
(Crystal 1.19.1, LLVM 22.1.8), run:

```
Plain.new(:oops).message -> "oops"     Plain.new(42_i64).message -> "42"
Plain.new("x").message   -> "x"        Plain.new.message         -> "Plain"
Sub.new(:s).message      -> "s"        WithIvar.new("m") + code  -> ["m", 7]
raise Plain.new(:boom)   -> "boom"     e.backtrace.nil?          -> false
```

Byte-equal to CRuby's answers above. Two facts the design needed:
* an UNTYPED `message = nil` parameter monomorphizes per call site, so Symbol,
  Int64, String and no-argument sites all resolve — no union has to be spelled;
* NOT calling `super` still leaves a usable `backtrace` (Crystal initialises it
  lazily), so nothing else in the emitted Exception contract moves.

## The change

`src/codegen_crystal.c`, `cr_emit_class`, at the `synth_init` declaration and
its emission block. New predicate, and the constructor gains the message:

OLD (declaration, immediately after `synth_init`):

    int synth_init = !is_module && !ci->is_struct && !has_init && !inh_init &&
                     !cr_class_include_init(g, ci, 0) && ci->nivars > 0;

NEW (appended after it):

    /* Ruby's Exception.new takes ANY object and its message is that object's
       `to_s` (`raise MyError, :sym` answers "sym"); Crystal's takes
       `String | Nil`, so every other kind of message is a build error, and a
       class with ivars gets worse: the nil-seed constructor above shadows the
       message constructor entirely (`WithIvar.new("m")` — "given 1, expected
       0"). A user exception class with no `initialize` of its own or in its
       chain therefore gets a constructor that carries the message through
       Ruby's rendering; the class-name fallback for a NIL message stays where
       it is (the `to_s(io)` above reads `@message` nil). The UNTYPED parameter
       monomorphizes per call site, so no message kind has to be spelled.
       Excluded: a class whose Ruby parent is the runtime's synthetic
       StopIteration, whose emitted constructor already takes the message and
       adds Ruby's `result` slot. */
    const char *exc_sup = (!is_module && !ci->is_struct && !ci->is_data)
        ? cr_exception_superclass(g, ci) : NULL;
    int exc_init = exc_sup != NULL && !sp_streq(exc_sup, "StopIteration") &&
                   !has_init && !inh_init && !cr_class_include_init(g, ci, 0);

OLD (the emission):

    if (synth_init) {
      ... if (any) {
        buf_puts(b, "  def initialize\n");
        <ivar seeds>
        buf_puts(b, "  end\n");
      }
    }

NEW: the same block entered for `synth_init || exc_init`, whose header line is
`def initialize(message = nil)` when `exc_init`, and which ends with

        @message = message.nil? ? nil : message.to_s

before `end`. The condition inside becomes `if (any || exc_init)`, so a class
with NO ivars (`Plain`) now also gets the constructor.

## Residual (recorded, not fixed)

* A message whose `to_s` differs between the languages — a Hash renders
  `{1=>2}` in Ruby and `{1 => 2}` in Crystal — is not corrected here; the
  corpus has no such raise. `Exception#inspect`'s `#<Cls: oops>` text is a
  separate surface (the emitter does not claim `inspect` for these classes).
* A user exception class that defines `initialize` keeps its own constructor
  (`exc_init` is 0); passing it a value of a kind its parameters do not take is
  the parked parameter-widening model, not this rung.

## Measured, and REVERTED (net-negative on the ledger)

Built the rung and re-emitted: the manifest delta is 40 programs (every emitted
user exception class with no `initialize` of its own), the target plus 39 others.
Re-run through the corpus harness:

    39 of the 40 held their baseline PASS, 0 regressions,
    `test_exception_bare_new_in_class_method` BUILDFAIL -> DIFF  (0 PASS gained).

The DIFF is two lines, both PARKED rungs, and neither is this constructor:

* `Errno::ENOENT.new(:s).message` — CRuby answers the strerror text ("No such
  file or directory"), the emitter answers the argument's `to_s`. The parked
  per-name exception message surface.
* `e.is_a?(StandardError)` for a builtin exception the emitter puts on a shared
  Crystal base — `ClassInfo.parent` is -1 for a builtin parent, so Ruby's
  ancestry is not answerable (the row BLOCKERS has for the modifier-`rescue`
  ancestry, iteration 520).

So the rung buys a DIFF step and nothing else, and a BUILDFAIL -> DIFF is not
progress on its own: the tree was restored (`git checkout src/codegen_crystal.c`,
manifest from the pre-change copy). The exact diff is above, so the turn that
lands the ancestry fact can re-apply it directly.
