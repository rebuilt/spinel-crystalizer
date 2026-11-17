# Frozen String mutators: which names raise, and what raises first (iteration 3)

Item (b2): the frozen-proof predicate `cr_recv_is_frozen_str_value` exists and
`slice!` is its only user. Question: for which other Ruby String mutators can
the emitter claim Ruby's `FrozenError` WITHOUT also claiming a case where CRuby
raises something else? Ruby's mutability check is not uniformly first: an
argument conversion, an arity error, an index range or an option name can all
win the race, and a wrong-class raise is a hidden divergence, worse than the
refusal it replaces.

## Probe 1 — the receiver's mutability check, no-op and matching forms

`ruby fz_probe.rb` (CRuby 4.0.9, `# frozen_string_literal: true`, receiver
`s.dup.freeze`). Every one of these answers
`FrozenError: can't modify frozen String: "<content>"` **even when the operation
would change nothing** (so the raise needs no argument-value analysis):

```
concat(x) concat(sym) concat(int) concat(65,33) <<(x) <<(int) append? (NoMethodError:
  String has no `append` in 4.0)  update? (NoMethodError)
insert(0,X) prepend(X) prepend(sym) clear replace(X) replace(same) replace(int)
setbyte(0,65) setbyte(0,-1) aset(0,X) aset(0,1,X) aset(rx,X) hit
upcase! noop   "HELLO".upcase!  -> RAISES (no "returns nil" fast path)
upcase! downcase! capitalize! swapcase!
strip! noop ("hello".strip!) strip! lstrip! noop rstrip! noop lstrip!
chomp! noop chomp!(z) chomp!(llo) "chomp! empty" ("" also raises)
chop! chop! empty squeeze! noop squeeze!(l) squeeze!(z)
delete! noop delete! tr! noop tr! tr_s! noop tr_s!
gsub! noop gsub! sub! noop sub! gsub! str pat
delete_prefix! noop delete_prefix! delete_suffix! delete_suffix! noop
delete_prefix!(sym) slice!(1,2) slice!(9,2) slice!(z) slice!(rx)
force_enc same force_enc new force_enc bad encode! same encode! new unicode_norm!
```

The one mutator that does NOT raise: `scrub!` on clean text answers the receiver
unchanged (`scrub!`/`scrub!(?)` => "hello") — Ruby scans first, so a frozen
receiver with nothing to scrub is not modified. `scrub!` therefore stays out of
the claim set (the shipped `scrub!` arm keeps it).

## Probe 2 — what raises BEFORE the frozen check

```
<<(sym) <<(nil) <<(1.0) <<(obj)      -> TypeError: no implicit conversion of X into String
<<(to_str)                           -> FrozenError   (coercion succeeds, then frozen)
<<(-1) <<(2**40)                      -> RangeError: N out of char range
<<(0)                                -> FrozenError
insert(:z,X)                         -> TypeError (index conversion first)
insert(0,1) insert(0,nil)            -> TypeError (value conversion first)
insert(99,X) insert(-99,X)  (probe 1) -> IndexError: index 99 out of string
squeeze!(sym) delete!(sym) tr!(a,b) tr!(a,1)  -> TypeError (the tr sets convert first)
tr! tr_s! delete! (bad arity)        -> ArgumentError: wrong number of arguments
upcase!(2)                           -> ArgumentError: invalid option
upcase!(:ascii)                      -> FrozenError
clear(1) delete!() tr_s!(a) delete_prefix!() force_enc() force_enc(2) -> ArgumentError
gsub!(sym,x) gsub!(/h/,1) gsub!(/h/,Hash) gsub! blk sub! blk gsub!(s,s,fixed) -> FrozenError
sub!(/l/, nil)          (probe 1)    -> TypeError: no implicit conversion of nil into String
chomp!(sym) chomp!(int)              -> FrozenError (the separator converts AFTER)
strip!(1)                            -> FrozenError
aset(str|int|-1,X) aset(rng,X) aset(0,99,X) aset(rx,s) -> FrozenError
aset(-9,X) aset(-99,1,X)  aset(rx) miss (probe 1) -> IndexError (index first)
aset(99,X)                           -> IndexError: index 99 out of string
setbyte(0,sym)                       -> TypeError; setbyte(99,65) -> IndexError
setbyte(0,-1) setbyte(0,321) setbyte(-1,65) -> FrozenError
force_enc("nope") encode!("nope") encode!(invalid: :replace) -> FrozenError
```

Message text: `can't modify frozen String: "…"` with the receiver's `inspect` —
empty string `""`, escapes (`"a\tb\n"`) and UTF-8 (`"é"`) render as Ruby's
inspect does. `SpStr#inspect` in the runtime is `@io.to_s.inspect(io)`, so the
same text comes out of a mutable-String handle, and Crystal's `String#inspect`
matches for the immutable model — the message is right for either receiver kind.

## Conclusion (the claim set)

Claim the raise, evaluating receiver-then-arguments in Ruby's order, when the
receiver is `cr_recv_is_frozen_str_value` (String or SpStr kind) and the name
and argument shape are ones where nothing can raise first:

| name | gate |
| --- | --- |
| `concat` | any argc (0 args still raises; conversion is after) |
| `prepend` | argc>=1 |
| `replace`, `force_encoding`, `delete_prefix!`, `delete_suffix!` | argc==1, any kind |
| `clear` `chop!` `strip!` `lstrip!` `rstrip!` `upcase!` `downcase!` `capitalize!` `swapcase!` | argc==0 |
| `chomp!` | argc<=1 (the separator converts after) |
| `<<` | argc==1, argument a definite String/SpStr or an Integer literal codepoint in range |
| `squeeze!` | argc<=1 with a definite String argument |
| `delete!` | argc>=1, all arguments definite Strings |
| `tr!`, `tr_s!` | argc==2, both arguments definite Strings |
| `gsub!`, `sub!` | argc 2..3 (or a block), a String/Regexp pattern and a definite String replacement |
| `insert` | argc==2, index the literal `0` (valid for every String), value a definite String |
| `slice!` | unchanged — the shipped arm already claims it |
| `scrub!`, `[]=`, `setbyte`, `encode!` | NOT claimed (index/scan/keyword-hash seams) |

A *definite String* argument means a String literal, an `SpStr` value, or a
`TY_STRING` expression the emitter does not spell nil-tolerantly: `<<`/`insert`/
`tr!` convert their arguments first, so a nilable or Symbol argument must keep
the refusal.

## Targets this predicts

`test_string_frozen_mutation_raises` (`insert`+`prepend`+`<<` on a fzl literal,
its `String.new("hi")` tail already translates), `test_frozen_string_append_guard`
(`prepend` is its sole obstacle), `test_frozen_literal_hash_key` (`<<` on a local
whose only write is a frozen literal). `test_bundle_classd_43` (setbyte) and
`test_string_delete_prefix_suffix_bang` (delete_prefix! on a `String.new` local)
need other models and stay refused.

## The discriminating experiment: the `fzl` flag is NOT the pragma

The first implementation claimed the raise on the shipped frozen predicate and
`bash scripts/crystal_reject_test.sh` FAILED immediately on its own pin

```
expect_refuse "method '<<' is not available on this receiver" 's = "a"; s << "b"'
```

which the new arm compiled. `s = "a"` in a file with NO pragma is a MUTABLE
String for the oracle (CRuby run as plain `ruby FILE`), so a raise there is a
wrong answer, exactly the divergence the pin exists to catch.

Reading the parser settles it (`src/spinel_parse.c:182`):

```
/* The frozen_string_literal flag of the file's literals: 1, in every file. …
static int sp_src_file_fsl(const SpSrcFile *f) {
  if (f->parser.frozen_string_literal != PM_OPTIONS_FROZEN_STRING_LITERAL_DISABLED) return 1;
```

Spinel freezes EVERY literal (its mutable-string machinery needs the whole
program), and the `fzl` node flag the analyzer sets (`analyze_ct.c:475`,
`mv.frozen`) records THAT policy, not the source's pragma. Probed:

```
$ printf 's = "a"; s << "b"; p s\n' > fzl1.rb   # no pragma
… warning: `s` only ever holds frozen string literals …     (the C backend's own view)
$ printf 'p "a".frozen?\n' > fzl2.rb && ruby fzl2.rb
false                                            # the oracle's answer
```

So `fzl == 1` answers "frozen in Spinel"; the oracle answers frozen only when
**the file** carries `# frozen_string_literal: true`. The emitter could not see
the pragma — the `frozen?` arm even documents that ("which the emitter cannot
see -- so its refusal stands", codegen_crystal.c:36496), while the literal arms
of `cr_str_frozen_static`/`cr_str_value_is_fresh` read `fzl` as if it were the
pragma. That is a latent divergence already in the tree for
`p "lit".frozen?` in a non-pragma file (CRuby: false; emitted: true), and it
would have made this whole rung wrong.

## The fix that makes the rung honest

Record the pragma per FILE the way the `# spinel: defer-refusals` opt-out is
already recorded: the parser notes a file whose `magic_comment_list` carries
`frozen-string-literal: true` (Prism's list holds only comments ahead of the
first token, and only the LAST of a repeated key survives, which is CRuby's
rule — `parser.frozen_string_literal == ENABLED` plus a `true` comment present
distinguishes "pragma true" from "no pragma", which the parser's own flag
cannot because Spinel sets the option default to true). The node table keeps it
as a per-file byte, `nt_put_file_frozen_lit` / `nt_file_frozen_lit`, beside
`nt_put_file_defers`. The emitter then asks, per node, through its `node_file`:

* `cr_str_frozen_static`'s StringNode arm → `1` under the pragma, `0` without it
  (so `"lit".frozen?` answers CRuby's `false` in a plain file, and a mutator on
  a plain file's literal keeps its refusal);
* `cr_str_value_is_fresh`'s StringNode arm → fresh when the file does NOT freeze
  its literals (`"x".dup.concat("a").slice!(1,2)` mutates the wrapped value);
* every mutator raise in the table above, which now rests on a proof CRuby
  agrees with — `freeze`, `-@`, `MatchData#string`, a Hash key and a pragma
  literal.

`make test` runs because shared code (the parser and the node table) changed.

## Result

* Targets (all `# frozen_string_literal: true`, all measured byte-identical to
  CRuby through `scripts/crystal_corpus.sh`): `test_string_frozen_mutation_raises`
  (insert + prepend + `<<`), `test_frozen_string_append_guard` (prepend),
  `test_frozen_literal_hash_key` (`<<` on a local whose only write is a frozen
  literal) — 3 REFUSED→PASS; `test_string_slice_bang_two_arg_nonvar_recv`
  (iteration 2) holds PASS; `test_frozen_mutation_arg_eval_order` stays REFUSED
  at its Hash-`freeze` seam.
* Argument evaluation order verified by a hand-written probe (`concat`/`prepend`/
  `gsub!`/`<<` with a `note()` argument): every "arg:" prints before its raise —
  the old two-name arm dropped the arguments entirely, so this is a fix, not
  just an extension.
* A program that reopens `class String` with `strip!` keeps its own method
  (`cr_reopened_builtin_method` stands the arm down; it stays refused rather
  than answering the raise).
* Manifest delta and gate counts: recorded in the commit message and STATE.md.
