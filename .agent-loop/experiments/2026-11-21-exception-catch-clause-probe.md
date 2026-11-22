# 2026-11-21 — which `rescue` clause classes the emitter refuses (probe for the exception-catch item)

Question: the largest sole-obstacle bucket (93 programs) is `rescue NoMethodError`
and its reason claims "the exception a builtin operation raises is not Ruby's
class at every site". Is the refusal accurate, and is the whole family refused or
only the builtin-raise classes?

Hypothesis: after iteration 519 (`SpNamedError` carries Ruby's name at a mapped
builtin raise), 793 (the raise-class-value chain) and 908 (binop kind dispatch),
the raise side may answer Ruby's class everywhere these programs look, so the
gate may be stale for the common classes.

Commands (three programs, emit only, plus one build):

```sh
ruby e1.rb                      # reference answers
bin/spinel --target crystal e1.rb -S > e1.cr   # stderr names each refused line
```

| program | clause | gate verdict | CRuby `e.class` |
| --- | --- | --- | --- |
| `e1.rb` (fetch miss, `nil.foo`, `"x" + 1`) | `KeyError`, `TypeError`, `NoMethodError` | refuses at line 9 (`NoMethodError`) | `KeyError`, `TypeError`, `NoMethodError` |
| `e2.rb` (same without the `nil.foo` clause) | `KeyError`, `TypeError` | refuses at line 9 (`TypeError`) | `KeyError`, `TypeError` |
| `e3.rb` (fetch miss only) | `KeyError` | **accepted**, `unsupported=0` | `KeyError` |

Result: the refusal is accurate and narrow — a clause naming a class a *builtin*
operation raises (`NoMethodError`, `TypeError`, and `NameError`, measured the same
way on `e4.rb`) is refused at its own line; a clause naming a class whose raise the
emitter builds itself (`KeyError`) is accepted. CRuby answers the clause's own
class in every case, so nothing here shows a wrong answer: the refused programs
are refused because the *catch* side cannot be mapped, not because the raise side
answers the wrong name. `e3.rb` then BUILDFAILs, on an unrelated seam: a
Hash-typed block parameter's `fetch` emitted `sp_arr_fetch(h, "b")` against
`Hash(String, Int64)`. That error appears in ZERO build logs of the adopted run
(`grep -rl "sp_arr_fetch' to be Array" .agent-loop/corpus/20261121-141553/logs`
→ 0), so it is a bug to note, not a cluster to work.

Conclusion: the item is NOT a stale refusal — the honest fix needs a catch-side
mapping (a run-time Ruby-name test over `rescue Exception`, with the silent-miss
risk the reason names: Crystal raises `NilAssertionError`/`TypeComputationError`
where Ruby raises `NoMethodError`/`TypeError`). The unblock experiment for the
next turn is the hand-patch the `## NEXT` block names: take a program whose raise
is program-side (`raise NoMethodError, "m"`) and patch its clause to
`rescue Exception` + `sp_ruby_class_name(ex)`; if that agrees, the mapping is
sound for program raises only, and that scope must be stated in the arm's gate.
