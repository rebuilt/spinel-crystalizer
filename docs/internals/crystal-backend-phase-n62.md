# Phase n62 — a class VALUE's `new` dispatches at run time

`k.new(a0, a1)` where `k` holds a class had no run-time form: the old switch
demanded `argc == nparams == nrequired`, so a constructor with an optional
parameter matched NO class, the switch came out empty, and the call answered a
nil seed with no diagnostic (#4417). `cr_emit_class_value_new` now lowers the
call to an `if`/`elsif` chain over the program's classes — one direct
`Klass.new(...)` per class whose constructor takes the count (`nrequired <= argc
<= nparams`, `cr_ctor_takes_count` reading the ctor `Scope` through
`cr_ctor_scope_chain`) — with Ruby's `ArgumentError: wrong number of arguments
(given N, expected L..H)` else arm when no class can take the count. `case`/`when`
cannot carry it: `Class#===` is `is_a?`. What decides whether the arm fires at all
is the analyzer's own `TY_CLASS` fact on the receiver.

It stands down — emission byte-for-byte unchanged — when the receiver is a
constant read/path (the plain spelling already works), `self`, an instance
variable or a call (a `def self.make(x); self.new(x); end` tail and a
`Class.new(Base) { }` factory answer a value the chain cannot type; two baselined
PASSes BUILDFAILed until those shapes were excluded); when the program calls
`Class.new` (`cr_program_builds_class`), declares a Struct/Data/native class, has
a constructor with `*rest`/post-rest/`**kw`/`(...)`/keywords, passes a splat or
keyword argument, defines a method named `new`, or has no armless class beside the
arm classes.

Measured: emission-manifest delta exactly ONE program,
`test_class_value_new_optional_param`, BUILDFAIL→PASS byte-identical to CRuby; the
6-program subset (target, the two canaries, three class-value programs whose
claim sits inside an unrelated refusal) is 3 PASS / 3 REFUSED, 0 regressions.
Full gate green. HEAD reads 2,217 PASS, 0 regressions.
