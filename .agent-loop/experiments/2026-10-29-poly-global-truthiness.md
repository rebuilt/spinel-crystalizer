# Poly global truthiness: the `$DEBUG` canary (+1 PASS)

Date: 2026-10-29 (iteration 249)
Frontier item: the thread recorded at 245/247 — a poly global read is an SpValue
whose Ruby truthiness Crystal's conditions cannot see; `test_unassigned_global_in_and_or`
(still refused) is the canary.

## What the canary needs

```ruby
def show(backtrace) = (backtrace && $DEBUG) ? "bt" : "plain"
def either(b) = b || $nothing_set
p(true && $nothing_set)
p(false || $VERBOSE)
```

Three separate things, each measured:

1. **The accessor name.** `$DEBUG` generated `def self.DEBUG`, which Crystal
   parses as a constant and rejects. Every SpGlob name now goes through
   `cr_glob_member`, which prefixes an uppercase-first name with `g_`
   (`def self.g_DEBUG`, `SpGlob.g_DEBUG` on reads/writes).
2. **The condition.** `(backtrace && $DEBUG)` is a ParenthesesNode whose BODY is
   a StatementsNode, so the previous `&&`-in-a-condition probe never saw the
   operands. `cr_emit_cond` now unwraps a single-statement parenthesised body,
   asks `cr_cond_boxed` for each operand (boxed local OR poly global) and emits
   `(a && b)` with `.truthy?` on the boxed side. Instrumentation confirmed the
   predicate reaches it.
3. **The built-in default.** Ruby's own `$DEBUG`/`$VERBOSE` start **false**, not
   nil (an unset user global starts nil); `p(false || $VERBOSE)` answers false,
   and the emitted `SpValue.new(nil)` answered nil. Those two slots now
   initialize to false.

With all three the program is byte-identical to CRuby.

## Measurement

Manifest delta is two programs:

```
test_unassigned_global_in_and_or  REFUSED -> PASS
test_and_nullable_container_poly  BUILDFAIL -> BUILDFAIL (emission changed, status not)
```

0 PASS lost, no new DIFF.

Expected at HEAD: **PASS 1,115**, DIFF 70, BUILDFAIL 323, REFUSED 6,429.
