# A statically frozen Array's append family (the concat misfit fallback)

Date: 2026-11-17 (driver iteration 6)

## Question

`test/array_concat_frozen_misfit_fallback` still refuses: `a = [1].freeze`
then `a.concat(Obj.new, 3)`. `cr_frz_hash_mutator` claims a container mutator
only when the argument can be spelled into the *same* Crystal call (an Array
receiver claims only `clear`), so `concat` with a non-Array operand keeps the
whole-program refusal. Ruby's answer (the test's `.expected`) is: both
arguments are evaluated (`$concat_fallback_events == [:argument]` -- the
`to_ary` conversion NEVER runs), then `FrozenError`, and `a` still holds
`[1]`.

So the missing piece is not a better `concat`; it is the fact that a local
whose every write is `<container>.freeze` is frozen for its whole life, so
every mutation of it is an unconditional `FrozenError`.

## Measurement 1 -- does the frozen check come first for every Array mutator?

    $ ruby /tmp/frzp.rb     # [1, 2].freeze, one call per line
    concat-obj: FrozenError      concat-arr: FrozenError
    concat-none: FrozenError     concat-toary: FrozenError
    delete-hit: FrozenError      delete-miss: OK nil      <-- NOT first
    clear: FrozenError           clear-arg: ArgumentError <-- arity first
    push: FrozenError            push-none: FrozenError
    shift: FrozenError           pop: FrozenError
    insert-1: FrozenError        delete_at: FrozenError
    sort!: FrozenError           replace: FrozenError
    unshift: FrozenError

and `[1,1,2].freeze`:

    uniq! compact! flatten! reverse! rotate! sort! slice! fill map! -> FrozenError
    delete_if-noblk: OK #<Enumerator: ...>   any block-taking name, blockless,
                                             answers an Enumerator instead
    store: NoMethodError

Crystal has no `Array#append`-family frozen bit at all, and `[1].freeze.concat(3)`
does not even type-check (Array#concat takes an Array), so the raise must be
emitted instead of the call.

## Measurement 2 -- is the "every write is a freeze" proof enough?

Ruby has no unfreeze and `dup`/`clone` make a NEW object, so a local whose
every write is `<container expr>.freeze` holds a frozen container for its
entire life. `/tmp/frzp.rb` also confirms a `to_ary`-carrying operand does not
convert before the raise (`concat-toary: FrozenError`, and the corpus test's
own `[:argument]`), so the emitted form evaluates each argument as a statement
(in Ruby's order, at the call site) and then raises.

## Decision

Claim only the Array **append family** on such a receiver -- the shape whose
frozen check is measured to precede everything else at every arity the emitter
would produce: `concat` (any count), `push`/`append` (any count),
`<<` (one), `unshift`/`prepend` (one or more), `clear` (none).
`delete` (a miss answers nil), any block-taking name (blockless answers an
Enumerator), `store` (NoMethodError) and every name whose arity error precedes
the body stay out; so do Hash receivers (the existing `cr_frz_hash_mutator`
already covers their measured shapes).

The emitted value is a `NoReturn` raise, so an unsound proof would crash the
build rather than print a wrong answer:

    (arg1; arg2; raise FrozenError.new("can't modify frozen #{sp_ruby_class_name(a)}: #{a.inspect}"))

## Landed

Committed in driver iteration 4 with the manifest delta of exactly one program
(`test/array_concat_frozen_misfit_fallback` REFUSED -> PASS, byte-identical to
CRuby), gate green. The Hash arm of `cr_frz_hash_mutator` also accepts a plain
GLOBAL read as its receiver (a re-read of a global is effect-free like a local
or ivar); no corpus program emits it, so the manifest delta stays at one.
