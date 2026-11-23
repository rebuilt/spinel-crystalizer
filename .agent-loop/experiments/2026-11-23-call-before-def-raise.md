# 2026-11-23 — a top-level call that runs before its `def` (phase n48)

Item: `STATE.md` `## NEXT` item 2 — "make the emitter raise Ruby's
`NoMethodError` at the top-level call sites where CRuby raises but the emitter
calls straight through".

## The divergence

Ruby defines a method when its `def` RUNS. The emitter hoists every method into
a table filled before the program body runs, so

```ruby
puts "before"
foo(1)          # Ruby: NoMethodError, exit 1
puts "not reached"
def foo(x); x * 2; end
```

printed all three lines and exited 0. `test/top_level_call_before_def_raises.rb`
is that program and sits at DIFF in the adopted baseline
(`test/crystal_diff_inventory.tsv` line 34, family `load-graph`).

## Gate design (each part measured)

The claim is deliberately narrow; every guard below came from a probe that would
otherwise give a wrong answer:

| guard | why |
| --- | --- |
| bare call (`recv < 0`), no block | a receiver call dispatches on a value, not on `main` |
| `cr_main_body_only(g, id)` — no `DefNode`/`ClassNode`/`ModuleNode`/`SingletonClassNode`/`BlockNode`/`LambdaNode` in the parent chain | inside a method/class body the call may run at any later time; inside a BLOCK Ruby raises too (`p5.rb`) but the block's value and the iterator's are at stake, so that shape keeps the hoisted call |
| name does not start with `__` | the analyzer synthesises `__cmp_clamp__0`, `__int_remainder__1`, … whose `def` line is not the source's; without this guard two REFUSED programs (`test/clamp_nil_open_bounds.rb`, `test/integer_extra_methods.rb`) emitted a raise for a name Ruby never uses |
| not in `object_instance_method_name` / `object_public_method_name` | `sleep`, `rand`, `puts`, … are Kernel/Object methods: a call before `def sleep` answers the BUILTIN in Ruby (`p1.rb`, `p8.rb` — both refused for the def's rest parameter, so measured through the name list instead) |
| not `cr_program_object_method` | a `class Object; def foo; end; end` body that has RUNN puts `foo` on main |
| `cr_main_scope_dynamic(g)` — no `include`/`prepend` (per `ClassInfo`) and no `eval`/`*_eval`/`define_method`/`attr*`/`alias_method`/`extend` call anywhere | those put a method on main without a `def` line the emitter can order |
| earliest top-level `def` of the name has `node_line` strictly greater than the call's | the ordering question itself; the scope test is `cr_toplevel_defines_method`'s own (`class_id < 0`, not a cmethod, not a proc form, `def_node >= 0`) |
| every argument is `cr_node_is_pure_read` | Ruby evaluates arguments (printing them) before it raises; a literal/local/ivar/self is unobservable, anything else stands down |
| no `"`/`\`/newline in the name | the message is emitted as a Crystal string literal |

The raise is `raise(SpNamedError.new("NoMethodError", "undefined method 'foo'
for main"))` plus `g->uses_named_error = 1` — the loop's existing convention,
with `main` as Ruby names the top-level self. The corpus oracle compares stdout
and exit status only, so an uncaught raise that exits 1 with the right stdout is
a PASS.

## Probes (all in `/tmp/exp/n48`, stdout+exit against live CRuby)

| probe | shape | CRuby | after the change |
| --- | --- | --- | --- |
| `p9.rb` / `top_level_call_before_def_raises.rb` | call before its only def | prints `before`, exit 1 | AGREE |
| `p6.rb` | `missing_side(missing_arg)`, both defs later | prints `start`, exit 1 | AGREE (the ARGUMENT call is the one claimed) |
| `p3.rb` | a stored lambda calling a later def | prints `stored`, exit 0 | AGREE (not claimed: call inside a lambda) |
| `p4.rb` | call inside a `def` body | prints `declared`, exit 0 | AGREE (not claimed) |
| `p5.rb` | `[1].each { early(1) }` before the def | exit 1 | DIFF — deliberately not claimed (block body) |
| `p7.rb` | call, then `class Object; def foo`, then `def foo` | exit 1 | DIFF — deliberately not claimed (`cr_program_object_method`) |
| `p1.rb`, `p8.rb` | `sleep(0)` / `rand(2)` before `def sleep`/`def rand` | exit 0 | refused anyway (rest parameter); the name-list guard is what makes them safe |
| `p10.rb` | `begin; nope(1); rescue NoMethodError => e` | prints the class and message | REFUSED — the rescue claim is the parked n44 item, so no ledger case is possible here (and `expect_agree` merges stderr, which would compare backtrace text) |

## Measurement

Whole corpus, `python3 /tmp/exp/n48/fired_scan.py` (emits all 9,159 programs with
the current compiler and looks for the emitted raise): **exactly one program
takes the arm — `test/top_level_call_before_def_raises.rb` (DIFF → PASS)**. The
emission manifest delta is exactly that one program (`test/crystal_emission_manifest.txt`:
one hash line). `scripts/crystal_corpus.sh` over that one program: PASS 1.
Gate green (`agree=131 refuse=17 diverge=0`, inventory 34 rows, manifest 2,329
emitted), `crystal_status.sh --check` PASS.

`test_top_level_call_before_def_raises` keeps its inventory row until the next
adoption, because the committed baseline still carries its DIFF verdict.

## Process finding

Two measurement bugs surfaced: the corpus key is the path with `/` → `_`, so
`$SRC/${key}.rb` silently misses every program in a `test/` SUBDIRECTORY (an
earlier scan therefore under-counted, and a "before" comparison on two
non-existent files read a stale `/tmp` binary instead of failing); and a
`git archive` build tree needs the gitignored `local.mk` to link `-lcrypt`.
