# File::SEPARATOR is a String; Process.spawn with out:/err: redirects

## Hypothesis

`test/file_null_constant.rb` has two independent seams:

1. The constant path `File::SEPARATOR` is emitted verbatim, and Crystal's
   `File::SEPARATOR` is a `Char` (`'/'`) where Ruby's is the String `"/"`.
   `File::PATH_SEPARATOR` does not exist in Crystal at all (Ruby: `":"`).
2. `Process.spawn(cmd, *args, out: <path>, err: <path>)` is emitted verbatim
   and Crystal has no `Process.spawn`. Its asynchronous spawner is
   `Process.new(command, args, input:/output:/error:)`, whose stream arguments
   are `IO | Process::Redirect`, not a path, and whose DEFAULT is
   `Redirect::Close` where Ruby's is inherit.

## Commands and results

Emit and build the program with the spawn lines removed:

```sh
head -25 test/file_null_constant.rb > /tmp/exp/fnc/a.rb
bin/spinel --target crystal /tmp/exp/fnc/a.rb -S > /tmp/exp/fnc/a.cr
crystal build --release -o /tmp/exp/fnc/a.bin /tmp/exp/fnc/a.cr
```

The only differing line against CRuby 4.0.9 is

```
-["/dev/null", "/"]
+["/dev/null", '/']
```

Crystal constants (probed):

```sh
crystal eval 'p File::SEPARATOR; p File::PATH_SEPARATOR'
# => '/' ; Error: undefined constant File::PATH_SEPARATOR
```

Ruby 4.0.9: `p File::SEPARATOR` -> `"/"`, `p File::PATH_SEPARATOR` -> `":"`.

`Process.new`'s signature (probed) takes `output : Stdio = Redirect::Close`,
where `Stdio = IO | Redirect`; a String is rejected. Opening the path in the
parent and handing the IO works, and the child keeps its own descriptor after
the parent closes its copy:

```crystal
io = File.open(File::NULL, "w")
pr = Process.new("echo", ["SHOULD-NOT-APPEAR"], output: io, error: io)
p pr.pid.class   # Int64
io.close
p pr.wait.success?  # true
```

`Process::Redirect::Inherit` is a member of `Redirect` and reproduces Ruby's
"an unset stream is inherited" default (Crystal's default, `Close`, does not).

Hand-patched full program (`a.cr` + the appended spawn block, with
`File::SEPARATOR` written as the String literal) is **byte-identical** to
CRuby 4.0.9:

```
"/dev/null"
String
9
"/dev/nullx"
true
"/dev/null"
"/dev/null"
["/dev/null", "/"]
0
redirected
```

So the two pieces land together as one program gain.

## Design

- `cr_const_remap`: `File::SEPARATOR` -> `"/"`, `File::PATH_SEPARATOR` -> `":"`,
  gated on no program class named `File` (the existing open-flag arm's rule).
- `cr_call_remap`: `Process.spawn` on the `Process` constant with a trailing
  keyword hash whose literal Symbol keys are only `out`/`err`, each value a
  String (opened `File.open(v, "w")`) or an IO (passed through). The emitted
  form binds temps, closes the parent's own copies after the spawn, and answers
  `.pid`; every stream the call does not name is `Process::Redirect::Inherit`.
  Anything else (another option, a `**` splat, a computed key, a non-String/IO
  stream value, a command that is not a plain String literal) keeps a named
  refusal.

## Residual

- Ruby's `spawn` falls back to `/bin/sh` for a single-string command containing
  shell metacharacters; Crystal's `Process.new` has no such fallback. The arm
  therefore claims a command that is a String LITERAL with no whitespace or
  shell metacharacter.
- A spawn whose exec fails raises Crystal's `File::NotFoundError` where Ruby
  raises `Errno::ENOENT` (a separate error-class rung; no corpus program in
  this arm's shape observes it).
- A path opened for a redirection is opened in the PARENT here (Ruby opens it in
  the child), so an unopenable path raises in the parent at spawn time with
  Crystal's IO error class.
