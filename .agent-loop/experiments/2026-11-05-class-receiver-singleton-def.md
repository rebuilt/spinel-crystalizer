# A singleton def on a parenthesised CLASS receiver (iteration 752, 2026-11-05)

## Item

`test_singleton_deep_paren_class_receiver`.

## Measurement

```ruby
class ParenClassReceiver
  def (self).shallow = 1
end
def (ParenClassReceiver).constant_shallow = 2
class ParenReceiverHost
  def (((((((((ParenClassReceiver))))))))).from_other = 10
end
p ParenClassReceiver.constant_shallow, ParenClassReceiver.from_other
```

Three failures: the top-level `def (Klass).m` receiver is wrapped in
parentheses (the iteration-749 wrapper only looked at a bare ConstantRead), and
a `def (OtherKlass).m` written inside ANOTHER class body was emitted as a
`def self.m` of that host class. Reopening the target inside the host
(`class ParenReceiverHost; class ParenClassReceiver`) defines the nested
`ParenReceiverHost::ParenClassReceiver`, not the top-level class.

## Change

- `cr_def_recv_peel` unwraps the Parentheses/Statements chain of a def receiver
  so Pass 1's constant-receiver test sees the class however it is written.
- `cr_emit_class`'s body loop, for a def whose peeled receiver is a DIFFERENT
  program class, emits the method inside an ABSOLUTE reopening
  (`class ::OtherKlass`) instead of as a method of the host.

## Result

Manifest delta exactly ONE program: `test_singleton_deep_paren_class_receiver`
BUILDFAIL→**PASS**, byte-identical to CRuby (`1, 9, 2, 16, 10`). No PASS
regression, no new DIFF. Gate green (manifest PASS, inventory PASS at 32 rows,
ledger agree=108 refuse=19 diverge=2). Counts at HEAD expected: **PASS 1,659 /
DIFF 32 / EXITDIFF 2 / BUILDFAIL 260 / REFUSED 7,207** (the DIFF count includes
iteration 750's `test_case_when_matcher_any_subject`, whose row is owed at
adoption).
