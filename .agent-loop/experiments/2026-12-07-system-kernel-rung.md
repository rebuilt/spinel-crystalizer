# 2026-12-07 — `Kernel#system` (phase n312)

## Item

`test_system_as_block_tail` was the largest sole-obstacle bucket of the newest
full run: three programs whose only refusal reason is `Kernel#system`
(`test_system_as_block_tail`, `test_system_splat_kernel_receiver`,
`test_tail_system_p_value`).

## What CRuby answers (probes, CRuby 4.0.9)

The answer is a Process::Status, true, false **or nil**, so an arm that emitted
`Process.run(...).success?` would be wrong in two ways. `test/tail_system_p_value`
prints the value, which pins the rule down:

- `system("/bin/false")` → `false`, `system("/bin/true")` → `true`;
- `system("nonexistent-zzqq")` → `nil` (and `$?` still holds the *previous*
  child's status);
- `system("echo hi", out: "/dev/null")` → `true`.

Whether Ruby runs `/bin/sh -c` is decided by the single argument's content. The
first probe used `/bin/true` and was useless — the shell always exits 0 — so the
discriminator is the *nil* answer: `system("zzqq<c>")` returning nil proves Ruby
did **not** hand it to a shell (it tried to exec a program named `zzqq<c>`).
With that, `/tmp/opencode/i27/meta_probe.rb` measures the metacharacter set and
`/tmp/opencode/i27/builtins2.rb` the shell-word set:

- metacharacters (shell form): `\n " # $ & ' ( ) * ; < = > ? [ \ ] \` { | } ~`
  — note `=`, `,`, `!`, `^` and `%` are **not** in the set, and a lone space is
  not either;
- first-word shell words (shell form): `break case continue do done elif else
  esac eval exec exit export for if readonly return set shift then times trap
  unset until while : .` — while `cd`, `wait`, `read`, `alias` and `type` answer
  nil, i.e. they are exec'd and not found.

Both sets are emitted as the runtime's `SP_SYSTEM_META` / `SP_SYSTEM_WORDS`.

## Crystal constraints found by experiment

- `Process.run(*arr)` does not compile: Crystal cannot splat an Array into a
  `*rest` parameter. So the helper takes the whole `Array(String)` and calls
  `Process.run(words[0], words[1..])`.
- `rescue Errno::ENOENT` does not compile either; the Crystal classes are
  `File::NotFoundError | File::Error | IO::Error`.
- `Proc(Nil).new { … }` discards the block's value, so `p()` cannot be spelled
  that way; it needs its own emitter arm (see below). (`p(1, 2)` prints `{1, 2}`
in Crystal and `1\n2` in Ruby, so the multi-argument form is left alone.)
- Ruby flushes `$stdout`/`$stderr` before forking (`rb_io_run_shell` does it for
  the shell form, `syswait` for the child, so the parent's buffered text always
  precedes the child's). The helper calls `STDOUT.flush`/`STDERR.flush` first.

## Emission shape

    sp_system([*(["echo", "hi"])])        # splat argument
    sp_system([("x = 1; /bin/echo 5")])   # one argument
    sp_system(["/bin/echo", "hi"])        # literal list
    sp_system([*(a), "z"])                # splat beside a literal

The literal-argv form is built inline from the argument nodes; `cr_value_is_spstr`
element becomes `(expr).to_s` because a mutable-String argument would not type
check into `Array(String)`. An argument whose analyzer type is not string-shaped
is refused by name, as is a splat whose type is not a String array — an
`Array(SpValue)` carrier would not compile against the helper, and refusing names
the construct instead of shipping a placeholder.

## Measured result

    bash scripts/crystal_corpus.sh /tmp/opencode/i27/sys3.txt /tmp/opencode/i27/sys3 3

    PASS test_system_as_block_tail
    BUILDFAIL test_system_splat_kernel_receiver
    PASS test_tail_system_p_value

`test_system_splat_kernel_receiver` reaches `system` and now passes it: its
remaining error is `undefined method 'wait' for Process.class`, the parked
`Process.wait` seam, so it is a REFUSED→BUILDFAIL exposure, not a regression.

## The bare-`p` piece found on the way

`test_tail_system_p_value` prints `p system(...)`. The block tail of that program
is a bare `p`, which the emitter translated to Crystal's `p()` — whose answer is
the empty Tuple, printed as `[]` by the *next* line, where Ruby answers nil and
prints nothing. A first version emitted `nil.tap { STDOUT.puts() }`, which failed
to build: `nil` is not invocable. The arm now emits the print as a statement in a
begin block and answers `nil` plainly. Its manifest cost is zero: no other corpus
program contains a bare `p`/`pp` call, so the emission delta is exactly the three
`system` programs.
