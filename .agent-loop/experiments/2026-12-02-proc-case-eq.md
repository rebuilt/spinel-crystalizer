# Proc#=== calls the proc (phase n209)

## Question

`test/proc_case_eq.rb` was REFUSED with one reason, `a lambda/proc` at line 1.
Ruby's `Proc#===` is `call` (probed on CRuby 4.0.9 below), and Crystal's `Proc`
has only `==` (identity). Two shapes appear in the program:

```ruby
even = ->(x) { x.even? }
puts(even === 4)      # explicit call
r = case 5 when even then "even" else "odd" end   # subject case label
```

## Probe

```
$ ruby -e 'even = ->(x) { x.even? }; p(even === 4); p(even === 3);
            p(case 5 when even then "even" else "odd" end);
            pr = proc { |x| x.to_s }; p(pr === nil)'
true
false
"odd"
""
```

So `===` is the call for both the explicit site and a `when` label, the answer
is the proc's value (a case only tests its truthiness), and a lenient proc
accepts nil. The committed `.expected` agrees.

## AST facts (bin/spinel --dump-ast)

* the explicit site is `CallNode ===` (node 11) whose `receiver` is the
  `LocalVariableReadNode` for `even`;
* a `when` label read (node 25) is a direct child of the `WhenNode`
  (`conditions`) whose parent is the subject `CaseNode` — no ArgumentsNode
  wrapper.

## Change

1. `cr_emit_call_special`: a one-argument, blockless, non-safe-nav `===` whose
   receiver is a pinned proc literal emits `(recv).call(arg)`.
2. `cr_proc_local_uses_ok`: a `===` site (1 argument, `nparams == 1`) and a
   subject-case `when` label are call uses, so the literal is pinned.
3. `cr_proc_param_spell`: a `===` operand types the proc's first parameter the
   way a `.call` argument does (the parameter kept the Integer default
   otherwise).
4. `cr_emit_case`: any when-label that resolves to a pinned proc lowers the
   case to an if/elsif chain over a single-evaluation subject temp
   (`__spcqN`): a proc label is `(<label>).call(<temp>)`, every other label
   keeps `(<label>) === <temp>`, and a Regexp label in a backref-reading
   program still goes through `SpLM.case_eq`.

A proc of any other arity as a label or `===` receiver keeps the refusal (a
strict lambda raises in Ruby; a lenient proc would need nil padding), and an
inline lambda label (`when ->(x) { ... }`) stays refused because the literal is
never pinned.

## Result

Emission-manifest delta is exactly ONE program, `test_proc_case_eq`
REFUSED→**PASS** byte-identically to CRuby (`true/false/odd`).
`test_proc_case_eq_value` and `test_proc_case_eq_param_type` are partially
pinned now but stay REFUSED at their next seams (inline lambda label / mixed
literal read; `Proc#yield` and a poly ivar). `test_proc_case_eq_bare_return`
keeps its three refusals (`return`/`next` in the proc bodies).
