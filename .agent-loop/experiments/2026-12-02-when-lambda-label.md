# A `when` label that IS a proc literal, and a proc used only through labels

Phase n210, iteration 24 of the 2026-12-02 run. Continuation of n209
(`Proc#===` on an explicit site and on a case label).

## Hypothesis

n209 taught the emitter that `case v when pr` is `pr === v` (a CALL of the
label) and that the label's parameter takes the type of the `===` operand, but
only for a proc bound to a LOCAL:

- `cr_proc_local_uses_ok` accepts a `WhenNode` parent as a call use, so
  `long = ->(s) { ... }; case "seven" when long` was already pinned;
- `cr_proc_param_spell` reads a `===` call site's argument, so a local whose
  only label use is a `when` kept no type and was refused.

An INLINE literal label (`case 7 when ->(n) { n.even? }`) was never pinned at
all: the no-binding scan in `cr_scan_proc_literals` requires the literal's
parent to be a `.call` with the literal as receiver.

## Probe

```sh
bin/spinel --target crystal test/case_when_proc_param_type.rb -S   # rc 1
bin/spinel --target crystal test/case_when_lambda_predicate.rb -S  # rc 1
```

Split probes (`/tmp/exp/n210/{a,b,c,d}.rb`):

- `a`: `long = ->(s) { s.length > 4 }` + `case "seven" when long` → **rc 0**,
  emits `long = ->(s : String) { ... }` then `if ((long).call(__spcq0))`.
  So the local-bound scalar shape already worked end to end.
- `c`: `up = proc { |s| ... }` + `case "ab" when up` → **rc 0**.
- `b`: the inline `case 7 when ->(n) { n.even? }` → rc 1, "a lambda/proc".
- `d` (and `g`): the class-valued scrutinee `case x.class when ->(b) { b ==
  Story }` → rc 1, and the FIRST refusal is `method 'class' is not in the
  Crystal subset`, not the lambda: a `.class` read outside a print argument is
  refused by the method allowlist (`p x.class` works, `y = x.class` and
  `case x.class` do not).

## Conclusion (what was implemented)

1. `cr_proc_when_subject(use)` answers the enclosing `CaseNode`'s predicate
   when `use` is a `when` condition of a SUBJECT case.
2. `cr_proc_spell_subject(subj)` spells that subject's analyzer type as the
   label's parameter type, refusing a `TY_CLASS` subject and a mutable-String
   subject (`cr_value_is_spstr`): its emitted value is an `SpStr` handle while
   the parameter would be a plain `String`.
3. `cr_proc_param_spell` uses it in BOTH shapes: the `wid < 0` inline branch
   (a literal with no binding) and the call-site walk over a bound local's
   reads (`wid >= 0`), which now accepts a read whose parent is a `WhenNode`.
4. `cr_scan_proc_literals`' no-binding scan pins an inline proc/lambda whose
   use is a `when` label, requiring exactly ONE parameter (Ruby's `===` supplies
   one argument; another arity keeps the named refusal) and a spellable subject.

The class-valued scrutinee is NOT taken: `.class` as a case subject is refused
before the lambda is reached, so it stays an honest refusal with the allowlist's
own message. `test/case_when_lambda_predicate.rb` therefore remains REFUSED
(2 unsupported: the two class-value labels).

## Measurement

```sh
bin/spinel --target crystal test/case_when_proc_param_type.rb -S > p.cr
crystal build --release -o p.bin p.cr && ./p.bin > got.out
ruby test/case_when_proc_param_type.rb > ref.out
diff ref.out got.out      # identical
```

The inline labels emit `(->(n : Int64) { n.even?() }).call(__spcq4)`.

Manifest delta (`crystal_emission_manifest.sh check`) is exactly one program,
`test_case_when_proc_param_type` NEW-EMIT; no other program's emission moved,
so the `wid >= 0` arm changes nothing on the corpus.

Corpus subset (511 programs named `*proc*`/`*lambda*`/`*block_param*`/`*case*`):
100 PASS / 2 DIFF / 1 BUILDFAIL / 408 REFUSED, 0 PASS regressions and no
REFUSED→BUILDFAIL exposure; the only status move is the target REFUSED→PASS
(the four further REFUSED→PASS rows are the post-baseline n207–n209 gains the
baseline file has not adopted yet).
