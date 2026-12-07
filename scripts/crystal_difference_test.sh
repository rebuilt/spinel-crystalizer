#!/usr/bin/env bash
# The Crystal backend's difference ledger. For each named Ruby-vs-Crystal
# difference (see the "Crystal for Rubyists" reference), pin its honest
# disposition:
#
#   AGREE   -- we translate it and the output is byte-identical to CRuby.
#   REFUSE  -- we refuse cleanly, naming the construct (the honesty gate).
#   DIVERGE -- we emit it but it differs from CRuby on a known edge; documented,
#              not hidden. If one ever starts agreeing we are told to promote it.
#
# This is the executable form of "what we handle / refuse / diverge." It is a
# regression net for the subtle translations (nil-on-miss [], attr_*, autosplat,
# string quoting) and an honesty ledger for the gaps that cannot be closed
# (no runtime metaprogramming, no untyped). It complements crystal_reject_test.sh,
# which pins refusal messages in isolation.
#
# Usage: crystal_difference_test.sh [--jobs N] [path-to-spinel]
#
# --jobs N (or CRYSTAL_DIFF_JOBS) runs N cases at once. Every case gets its own
# temp directory and its own CRYSTAL_CACHE_DIR, so builds cannot race; results
# are aggregated in declaration order, so the output is deterministic. The
# default is 1 (sequential).
set -u
cd "$(git rev-parse --show-toplevel)" || exit 1

SPINEL="${SPINEL:-bin/spinel}"
JOBS="${CRYSTAL_DIFF_JOBS:-1}"
WORKER_CASE=""
while [ $# -gt 0 ]; do
  case "$1" in
    --jobs)
      [ $# -ge 2 ] || { echo "crystal-difference-test: --jobs needs a number" >&2; exit 2; }
      JOBS=$2; shift 2 ;;
    --worker)
      [ $# -ge 2 ] || { echo "crystal-difference-test: --worker needs a directory" >&2; exit 2; }
      WORKER_CASE=$2; shift 2 ;;
    -h|--help)
      awk 'NR>1 { if (/^#/) print; else exit }' "$0"; exit 0 ;;
    *)
      SPINEL=$1; shift ;;
  esac
done
case "$JOBS" in
  ''|*[!0-9]*) echo "crystal-difference-test: --jobs must be a positive integer" >&2; exit 2 ;;
esac
[ "$JOBS" -ge 1 ] || { echo "crystal-difference-test: --jobs must be >= 1" >&2; exit 2; }

CRYSTAL="${CRYSTAL:-crystal}"
COLLECT=0
if [ "$JOBS" -gt 1 ] && [ -z "$WORKER_CASE" ]; then COLLECT=1; fi

tmp=$(mktemp -d /tmp/spinel-crystal-diff.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
ok=1
n_agree=0; n_refuse=0; n_diverge=0
CASE_SEQ=0
CASE_DIR="$tmp/cases"
mkdir -p "$CASE_DIR"

have_crystal=1
command -v "$CRYSTAL" >/dev/null 2>&1 || { have_crystal=0; echo "note: '$CRYSTAL' not found; AGREE/DIVERGE build checks skipped"; }

# emit_cr <label> <ruby source> : write $tmp/<label>.{rb,cr}; return 0 iff emitted.
emit_cr() {
  printf '%s\n' "$2" > "$tmp/$1.rb"
  if ! "$SPINEL" --target crystal "$tmp/$1.rb" -S > "$tmp/$1.cr" 2> "$tmp/$1.emit"; then
    return 1
  fi
  return 0
}

# expect_agree <label> <ruby source> [needles] : transpile, build, run both,
# byte-compare; optional |-separated substrings must appear in the emitted .cr.
expect_agree() {
  local label="$1" src="$2" needles="${3:-}"
  if [ "$COLLECT" = 1 ]; then
    new_case agree "$label"
    printf '%s\n' "$src" > "$CASE_PATH/src.rb"
    [ -n "$needles" ] && printf '%s\n' "$needles" > "$CASE_PATH/needles"
    return
  fi
  if ! emit_cr "$label" "$src"; then
    echo "FAIL [agree $label]: refused, but should translate: $(head -1 "$tmp/$label.emit")"
    ok=0; return
  fi
  if [ -n "$needles" ]; then
    local n
    while IFS= read -r n; do
      [ -n "$n" ] || continue
      if ! grep -qF "$n" "$tmp/$label.cr"; then
        echo "FAIL [agree $label]: emitted Crystal does not contain: $n"
        ok=0
      fi
    done < <(printf '%s\n' "$needles" | tr '|' '\n')
  fi
  if [ "$have_crystal" = 0 ]; then n_agree=$((n_agree+1)); return; fi
  ruby "$tmp/$label.rb" > "$tmp/$label.rbout" 2>&1
  if ! CRYSTAL_CACHE_DIR="$tmp/cache-$label" timeout 300 "$CRYSTAL" build --release -o "$tmp/$label.bin" "$tmp/$label.cr" 2> "$tmp/$label.build"; then
    echo "FAIL [agree $label]: emitted Crystal does not compile:"; head -3 "$tmp/$label.build"; ok=0; return
  fi
  "$tmp/$label.bin" > "$tmp/$label.crout" 2>&1
  if ! diff -q "$tmp/$label.rbout" "$tmp/$label.crout" >/dev/null; then
    echo "FAIL [agree $label]: output differs from CRuby:"; diff "$tmp/$label.rbout" "$tmp/$label.crout" | head -6; ok=0; return
  fi
  n_agree=$((n_agree+1))
}

# expect_agree_file <label> <ruby-file> : transpile a whole corpus test file,
# build and run it, and compare the Crystal output against the file's committed
# .expected (which is also the CRuby output, so CRuby itself is diffed in too).
# Used for the broad Struct surface, which is too large for an inline source.
expect_agree_file() {
  local label="$1" rb="$2"
  if [ "$COLLECT" = 1 ]; then
    new_case agree_file "$label"
    printf '%s\n' "$rb" > "$CASE_PATH/file"
    return
  fi
  if ! "$SPINEL" --target crystal "$rb" -S > "$tmp/$label.cr" 2> "$tmp/$label.emit"; then
    echo "FAIL [agree $label]: refused, but should translate: $(head -1 "$tmp/$label.emit")"
    ok=0; return
  fi
  if [ "$have_crystal" = 0 ]; then n_agree=$((n_agree+1)); return; fi
  ruby "$rb" > "$tmp/$label.rbout" 2>&1
  if ! diff -q "$rb.expected" "$tmp/$label.rbout" >/dev/null; then
    echo "FAIL [agree $label]: CRuby output no longer matches $rb.expected"; ok=0; return
  fi
  if ! CRYSTAL_CACHE_DIR="$tmp/cache-$label" timeout 300 "$CRYSTAL" build --release -o "$tmp/$label.bin" "$tmp/$label.cr" 2> "$tmp/$label.build"; then
    echo "FAIL [agree $label]: emitted Crystal does not compile:"; head -3 "$tmp/$label.build"; ok=0; return
  fi
  "$tmp/$label.bin" > "$tmp/$label.crout" 2>&1
  if ! diff -q "$tmp/$label.rbout" "$tmp/$label.crout" >/dev/null; then
    echo "FAIL [agree $label]: output differs from CRuby:"; diff "$tmp/$label.rbout" "$tmp/$label.crout" | head -6; ok=0; return
  fi
  n_agree=$((n_agree+1))
}

# expect_refuse <substring-of-diagnostic> <ruby source> : must exit non-zero and name the reason.
expect_refuse() {
  local want="$1" src="$2" out
  if [ "$COLLECT" = 1 ]; then
    new_case refuse "refuse"
    printf '%s\n' "$want" > "$CASE_PATH/want"
    printf '%s\n' "$src" > "$CASE_PATH/src.rb"
    return
  fi
  printf '%s\n' "$src" > "$tmp/refuse.rb"
  if out=$("$SPINEL" --target crystal "$tmp/refuse.rb" -S 2>&1); then
    echo "FAIL [refuse]: compiled, but must be refused: $src"; ok=0; return
  fi
  case "$out" in
    *"$want"*) n_refuse=$((n_refuse+1)) ;;
    *) echo "FAIL [refuse]: refused without saying why (wanted: $want)"; echo "$out" | head -3; ok=0 ;;
  esac
}

# expect_diverge <label> <note> <ruby source> : must EMIT (not be refused); we
# document that it differs from CRuby on a known edge. Builds+runs both and
# confirms they differ, so if it ever starts agreeing we are prompted to promote
# it to expect_agree.
expect_diverge() {
  local label="$1" note="$2" src="$3"
  if [ "$COLLECT" = 1 ]; then
    new_case diverge "$label"
    printf '%s\n' "$note" > "$CASE_PATH/note"
    printf '%s\n' "$src" > "$CASE_PATH/src.rb"
    return
  fi
  if ! emit_cr "$label" "$src"; then
    echo "FAIL [diverge $label]: refused, but should emit ($note)"; ok=0; return
  fi
  n_diverge=$((n_diverge+1))
  if [ "$have_crystal" = 0 ]; then return; fi
  ruby "$tmp/$label.rb" > "$tmp/$label.rbout" 2>&1
  if CRYSTAL_CACHE_DIR="$tmp/cache-$label" timeout 300 "$CRYSTAL" build --release -o "$tmp/$label.bin" "$tmp/$label.cr" 2> "$tmp/$label.build"; then
    "$tmp/$label.bin" > "$tmp/$label.crout" 2>&1
    if diff -q "$tmp/$label.rbout" "$tmp/$label.crout" >/dev/null; then
      echo "NOTE [diverge $label]: now AGREES with CRuby -- promote to expect_agree? ($note)"
    fi
  else
    echo "NOTE [diverge $label]: emitted but does not compile (a BUILDFAIL, not a clean divergence): $note"
  fi
}

# ---- parallel execution -----------------------------------------------------

# new_case <kind> <label> : allocate a case directory while collecting.
new_case() {
  CASE_SEQ=$((CASE_SEQ + 1))
  CASE_PATH="$CASE_DIR/$(printf '%04d' "$CASE_SEQ")"
  mkdir -p "$CASE_PATH"
  printf '%s\n' "$1" > "$CASE_PATH/kind"
  printf '%s\n' "$2" > "$CASE_PATH/label"
}

# worker_main <case-dir> : run one collected case. The existing expect_*
# functions do the work; this wrapper only converts their globals into a result
# line and a captured log. Each worker has its own temp dir and Crystal cache.
worker_main() {
  local d="$1" kind label want note src rb
  kind=$(cat "$d/kind")
  label=$(cat "$d/label")
  ok=1
  n_agree=0; n_refuse=0; n_diverge=0
  : > "$d/worker.log"
  case "$kind" in
    agree)
      src=$(cat "$d/src.rb")
      local needles=""
      [ -f "$d/needles" ] && needles=$(cat "$d/needles")
      expect_agree "$label" "$src" "$needles" > "$d/worker.log" 2>&1 ;;
    agree_file)
      rb=$(cat "$d/file")
      expect_agree_file "$label" "$rb" > "$d/worker.log" 2>&1 ;;
    refuse)
      want=$(cat "$d/want")
      src=$(cat "$d/src.rb")
      expect_refuse "$want" "$src" > "$d/worker.log" 2>&1 ;;
    diverge)
      note=$(cat "$d/note")
      src=$(cat "$d/src.rb")
      expect_diverge "$label" "$note" "$src" > "$d/worker.log" 2>&1 ;;
    *)
      echo "unknown case kind: $kind" > "$d/worker.log"
      ok=0 ;;
  esac
  if [ "$ok" = 1 ]; then
    printf 'PASS\t%s\t%s\n' "$kind" "$label" > "$d/result"
  else
    printf 'FAIL\t%s\t%s\n' "$kind" "$label" > "$d/result"
  fi
  return 0
}

# parallel_run : execute every collected case, then replay results in order.
parallel_run() {
  local dirs=() d status kind label
  mapfile -t dirs < <(find "$CASE_DIR" -mindepth 1 -maxdepth 1 -type d | sort)
  if [ "${#dirs[@]}" -eq 0 ]; then
    echo "crystal-difference-test: no cases collected" >&2
    ok=0
    return
  fi
  printf '%s\n' "${dirs[@]}" | xargs -P "$JOBS" -I{} \
    bash "$0" --worker {} "$SPINEL" >/dev/null 2>&1

  for d in "${dirs[@]}"; do
    if [ ! -f "$d/result" ]; then
      echo "FAIL [worker ${d##*/}]: produced no result"
      ok=0
      continue
    fi
    IFS=$'\t' read -r status kind label < "$d/result"
    [ -s "$d/worker.log" ] && cat "$d/worker.log"
    if [ "$status" = PASS ]; then
      case "$kind" in
        agree|agree_file) n_agree=$((n_agree + 1)) ;;
        refuse) n_refuse=$((n_refuse + 1)) ;;
        diverge) n_diverge=$((n_diverge + 1)) ;;
      esac
    else
      ok=0
    fi
  done
}

if [ -n "$WORKER_CASE" ]; then
  worker_main "$WORKER_CASE"
  exit 0
fi

# ---- AGREE: the backend translates these; output matches CRuby --------------

# Ruby's Float#ceil/#floor/#truncate(ndigits) cut the SHORTEST DECIMAL at the
# digit position: 2.678.ceil(2) is 2.68 (the product 267.80000000000001 rounds
# away from zero) where a scaled Float#ceil answers 2.67, and the answer keeps
# Ruby's class -- Integer for ndigits <= 0, Float above it.  Crystal has no
# such method at all.
expect_agree "float_decimal_ceil_floor" 'p 2.678.ceil(2)
p(-2.678).floor(2)
p 2.678.truncate(2)
p 2.00099.ceil(4)
p(-2.678).truncate(2)
p 1234.5.truncate(-2)
p 1234.5.ceil(-2)
p 1234.5.floor(-2)
p 4.9.ceil(0)
p(-0.0).ceil(1)
p 2.678.ceil(20)' 'sp_flt_digit'

# Ruby's `Math.<fn>` checks the argument's DOMAIN and raises Math::DomainError
# where Crystal's libm binding answers NaN: sqrt/log/log2/log10 below zero,
# log1p below -1, acosh below 1, asin/acos/atanh outside [-1, 1], gamma at a
# negative integer, lgamma only at -Infinity.  The non-raising edges are the
# point of the row: log(0) is -Infinity, log1p(-1) is -Infinity, atanh(1) is
# Infinity, gamma(0) is Infinity and lgamma(-1) is Ruby's [Infinity, 1].
expect_agree "math_domain_errors" 'begin; Math.sqrt(-2); rescue => e; p e.class; puts e.message; end
begin; Math.log(-1); rescue => e; puts e.message; end
begin; Math.asin(2); rescue => e; puts e.message; end
begin; Math.acosh(0.5); rescue => e; puts e.message; end
begin; Math.gamma(-1); rescue => e; puts e.message; end
begin; Math.log1p(-2); rescue => e; puts e.message; end
p Math.log(0)
p Math.log1p(-1)
p Math.atanh(1)
p Math.gamma(0)
p Math.lgamma(-1)
p Math.sqrt(2)' 'sp_math_dom'

# The boxed poly-value runtime (SpValue, sp_box, the scalar operators) is
# emitted into every program so a widened slot has a real Crystal type. Nothing
# in this test drives it yet, but the emitted file must still compile and run,
# and the runtime must be present -- otherwise a later phase that boxes into it
# would be building against a name that is not there.
expect_agree "runtime_skeleton" 'p 1 + 1' 'class SpValue|def sp_box'

# [] into a Hash/Array answers nil on a miss in Ruby; Crystal raises. We emit
# []? where the value is consumed as possibly-nil (cr_maybe_missing).
expect_agree "index_nil_on_miss" 'h = {a: 1}; p h[:b]'

# Single-quoted Ruby strings are double-quoted Crystal strings (single quotes
# are char literals in Crystal); backslashes are re-escaped so \n stays literal.
expect_agree "string_quoting" "p 'abc'"

# A Ruby String literal is the object `<<` mutates in place, so the local a
# mutator names is the shared buffer: the append is visible through every name
# that holds the same object, and `puts` keeps Ruby's trailing-newline rule.
expect_agree "string_literal_mutable_local" 's = "a"; t = s
s << "b"
s << "c"
p t
p s
puts s'

# attr_accessor/reader/writer become property/getter/setter; we emit explicit
# def/def x= methods, and a call to the generated accessor (c.x / c.x = v) must
# resolve against the class's readers[]/writers[], not just its def scopes.
expect_agree "attr_accessor" 'class C
  attr_accessor :x
  def initialize
    @x = 5
  end
end
c = C.new
p c.x
c.x = 9
p c.x'

# A top-level `X = Struct.new(:a, :b)` becomes a Crystal reference-type `class`
# with a positional `initialize`, readers and writers; member get/set round-trip.
expect_agree "struct_new" 'Point = Struct.new(:x, :y)
p Point.new(1, 2).x + Point.new(3, 4).y
a = Point.new(1, 2)
a.x = 10
p a.x'

# []= writes a member by symbol, string name or integer position (negative counts
# from the end) and answers the stored value. One overload set per distinct member
# type, so a heterogeneous struct writes without a union or a cast.
expect_agree "struct_aref_write" 'S = Struct.new(:a, :b)
s = S.new(1, 2)
s[:a] = 10
s["b"] = 20
s[-1] = 30
p (s[0] = 40)
p s.to_a
p (begin; s[9] = 1; "no"; rescue => e; e.class; end)
R = Struct.new(:name, :count)
r = R.new("a", 1)
r[0] = "b"
r[-1] = 2
p [r.name, r.count]'

# The broad Struct surface (top-level and nested classes, homogeneous and
# heterogeneous members, readers/writers, to_a/to_h/==/[]/[]=, block and
# implicit-self reads) as one file, pinned against the committed .expected.
expect_agree_file "struct_full" "test/crystal_struct.rb"

# A Data/Struct member a constructor site hands a maybe-nil value holds the nil
# (Ruby's member is a plain slot), so the emitted slot and ctor parameter are
# `T?` and the read keeps its nil; a read that cannot hold nil keeps the
# concrete slot (a missed gain, never a build error).
expect_agree "data_struct_nil_member" 'D = Data.define(:a, :b)
def maybe_nil(x) = x.zero? ? nil : x
d = D.new(a: maybe_nil(0), b: 1)
p d
p d.a
S = Struct.new(:x, :y)
s = S.new(maybe_nil(0), 2)
p s
p s.x
p [d].include?(D.new(a: maybe_nil(0), b: 1))' \
  '@a : Int64?|@x : Int64?'

# Ruby puts a `keyword_init: true` Struct's suffix in the class value's INSPECT
# only: p/pp render `K(keyword_init: true)` where #name and #to_s stay bare, and
# `keyword_init?` answers true for the keyword class, nil for a plain one. The
# rendered class value goes through a name shim carrying the suffix, so a
# plain Struct and Data keep the bare name.
expect_agree "struct_kw_class_value" 'K = Struct.new(:a, keyword_init: true)
J = Struct.new(:a)
j = J.new(2)
p K.name, K.to_s, K.inspect, K
p K.keyword_init?, J.keyword_init?
p j.class
k = K.new(a: 1)
p k.class
p k.class.inspect, k.class.to_s, k.class.name
p "#{K}"' \
  'SpKwClassName|def self.keyword_init?'

# A Struct's Ruby-member surface counts MEMBERS, not ivars: an ivar an
# attr_writer or an instance_variable_set creates is not a member (to_a and
# .members stay the member list, and the constructor takes the member arity),
# and the extra ivar is reached only through instance_variable_get/set, whose
# per-class surface carries just the names an instance_variable_set spells.
expect_agree "struct_extra_ivar_surface" 'S = Struct.new(:a)
s = S.new(1)
p s.to_a, S.members, s.instance_variable_get(:@z)
s.instance_variable_set(:@z, 5)
p s.instance_variable_get(:@z), s.to_a' \
  'when :"@z" then sp_box(@z)|when :"@z" then @z = sp_unbox_i(val)|def sp_ivar_set(v : S,'

# No array autosplat and a max block arity of 1 in Crystal; we destructure the
# yielded pair in the block body instead.
expect_agree "block_autosplat" '[[1,2],[3,4]].each { |a,b| p a+b }'

# P21: an empty `[]` widened by disagreeing SCALAR pushes becomes Array(SpValue);
# each push is boxed on the way in (sp_box) and the array inspects like CRuby's.
expect_agree "poly_scalar_array" 'a = []
a << 1
a << "x"
p a'

# P21.1: a multi-argument push is classified from EVERY argument, so a
# heterogeneous `push(1, "x")` widens instead of pinning Array(Int64) and then
# failing to build on the String.
expect_agree "poly_scalar_array_multipush" 'a = []
a.push(1, "x")
p a'

# P22h: a COMPARISON between method parameters the call sites widened to a mixed
# union (here `a <= b`, used with Int, Float, String, Bool and nil) is boxed to
# SpValue on both sides, so Crystal's Int64#<=(String) is never asked to resolve.
# SpValue's comparator answers true for a comparable pair and raises for a
# Ruby-illegal one (`1 <= "x"`), which the caller can rescue, matching CRuby.
expect_agree "poly_param_compare" 'def less(a, b)
  a <= b
end
p less(1, 2.0)
begin
  p less(1, "x")
rescue
  p false
end'

# P22i: a compound assignment to a CONCRETE SCALAR instance variable needs no
# boxing at all -- Crystal carries `@x += v` natively. This node used to be refused
# outright unless the whole-slot poly switch was on, which refused a plain
# `@count += n` on an Int64 ivar for no reason.
expect_agree "attr_op_write_answers_operand" 'class Reg
  attr_reader :value
  def initialize = @value = 1
  def value=(v)
    @value = v & 0x7f
  end
end

class Hold
  attr_reader :reg
  def initialize = @reg = Reg.new
end

local = Reg.new
h = Hold.new
regs = [Reg.new, Reg.new]
p(local.value += 200)
p(h.reg.value += 300)
p(regs[0].value += 400)
p regs[0].value
p(local.value |= 1)
p(h.reg.value += 8)
p h.reg.value
'

# n132: printf is format + a write to the stream, and answers nil. The Ruby
# formatter (not C's) supplies the string, so %b and %p are Ruby's; the emitted
# spelling is pinned so a drift back to Crystal's printf cannot pass silently.
expect_agree "printf_writes_the_ruby_format" 'printf("%d-%s\n", 42, "ok")
printf("%10d|%-10d|%-3d|\n", 7, 7, 99)
printf("%b|%08b|%#B|\n", 5, 5, 5)
printf("%p|%s\n", nil, [1, 2])
printf("%x %o %c\n", 255, 8, 65)
$stdout.printf("<%s-%d>", "io", 3)
puts
p printf("[%d]\n", 1)' 'STDOUT.print'

expect_agree "ivar_op_write_scalar" 'class Counter
  def initialize
    @count = 1
  end

  def bump(n)
    @count += n
  end
end

c = Counter.new
p c.bump(4)
p c.bump(2)'

# P22j: `x&.m` is `x.try { |t| t.m }`. The emitter ignored the node's
# `call_operator`, so every safe navigation became a plain `.` -- correct only for a
# receiver that cannot be nil. `try` is exact for both a nilable and a non-nilable
# receiver, which matters because Spinel's TyKind carries no nilability. (`&.` itself
# is unusable here: inside a parenthesised argument it is "unterminated call".)
expect_agree "safe_nav_nilable_ivar" 'class Holder
  def initialize(set)
    @item = "v" if set
  end

  def peek
    @item&.upcase
  end
end

p Holder.new(true).peek
p Holder.new(false).peek'

# P22j: an ivar assigned only inside a conditional is nilable, exactly as Ruby reads
# it. The declaration was `T` because the class HAS an initialize, and Crystal
# rejected the class with "instance variable '@combat' of Player must be Combat, not
# Nil".
expect_agree "conditional_ivar_is_nilable" 'class Slot
  def initialize(n)
    @v = n if n > 0
  end

  def get
    @v
  end
end

p Slot.new(3).get
p Slot.new(-1).get'

# P22k: a call to a user-defined method on a receiver whose class is not statically
# known is refused by name. Crystal's Array/Set spell `include?` as `includes?`, but a
# user class defines it under the Ruby name -- and on a union the two arms spell the
# method DIFFERENTLY, so neither name resolves `(Tags | Array(String))`.
expect_refuse "a call to a user-defined method on a receiver whose class is not statically known" 'class Tags
  def initialize(names); @names = names; end
  def include?(n); @names.include?(n); end
end
def found(v) = v.include?("ruby")
p found(Tags.new(["ruby"]))
p found(["ruby"])'

# Consistent dot notation / renamed predicates: File.exist? is File.exists?.
expect_agree "exist_to_exists" 'p File.exist?("/dev/null")'

# Trailing while/until are not Crystal syntax; we rewrite the modifier form to a
# leading loop.
expect_agree "trailing_while" 'n = 3; n -= 1 while n > 0; p n'

# P23: `$!` is the exception the innermost rescue clause is handling. The slot
# is a runtime class variable the clause sets on entry and restores on exit, so
# `$!` is that exception inside the clause and nil outside it; `.class` renders
# through the same name shim as any other receiver.
expect_agree "p23_last_error" 'begin
  raise ArgumentError, "boom"
rescue => e
  p $!.class
  p $!.message
end
p $!.nil?'

# P24: a class the program defines is emitted with the closest Crystal exception
# base, so it inherits Crystal's Exception#initialize and can be raised with a
# message; a namespaced user class resolves in rescue/raise (qualified emitted
# name). `raise "message"` becomes raise(RuntimeError.new(...)) because Crystal's
# raise(String) raises a bare Exception, not Ruby's RuntimeError.
expect_agree "p24_user_exception_message" 'class MyErr < StandardError; end
begin
  raise MyErr, "kaput"
rescue MyErr => e
  p e.message
end'

expect_agree "p24_namespaced_exception_rescue" 'module App
  class Error < StandardError; end
end
begin
  raise App::Error, "boom"
rescue App::Error => e
  p e.message
  p e.class
end'

expect_agree "p24_raise_string_is_runtime_error" 'begin
  raise "boom"
rescue RuntimeError => e
  p e.message
  p e.class
end'

# A bare `raise` with no `$!` raises RuntimeError with the EMPTY message (the
# "unhandled exception" line is only CRuby's default handler's stderr text, and
# `RuntimeError.new` alone answers "RuntimeError"). `$!` is DYNAMIC, so only a
# top-level statement outside any rescue/ensure/def/block takes this arm; a bare
# raise inside a rescue clause still re-raises the clause's exception.
expect_agree "bare_raise_runtime_error" 'r = (begin; raise; rescue RuntimeError => e; [e.class.to_s, e.message]; end)
p r
begin
  raise "x"
rescue
  begin
    raise
  rescue => e
    p [e.class.to_s, e.message]
  end
end' \
  'RuntimeError.new("")'

# A COMPUTED String message is Ruby's RuntimeError too. Crystal's `raise(String)`
# raises the bare Exception (`rescue RuntimeError` misses it, `e.class` renders
# Exception) and its `raise` will not take the mutable SpStr at all. The message
# is bound once, as Ruby evaluates it once, and tested for nil: the analyzer
# types `cond ? "a" : nil` as a String, and Ruby raises TypeError for a nil
# argument. `to_s` is the identity on a Crystal String and the content of the
# mutable buffer, and resolves on every member of a `String | SpStr` union.
expect_agree "raise_computed_string_is_runtime_error" 's = "cal" + "led"
begin
  raise s
rescue RuntimeError => e
  p [e.class.to_s, e.message]
end
begin
  raise String.new("mut")
rescue RuntimeError => e
  p [e.class.to_s, e.message]
end
begin
  raise s + "!"
rescue RuntimeError => e
  p [e.class.to_s, e.message]
end
begin
  raise ArgumentError, String.new("arg")
rescue ArgumentError => e
  p [e.class.to_s, e.message]
end
def pick(n)
  n.zero? ? "text" : String.new("buf")
end
begin
  raise pick(0)
rescue RuntimeError => e
  p [e.class.to_s, e.message]
end
begin
  raise pick(1)
rescue RuntimeError => e
  p [e.class.to_s, e.message]
end' \
  'RuntimeError.new(__sprs|TypeError.new("exception class/object expected")|ArgumentError.new((SpStr.new("arg")).to_s)'

# P25.0: valued control flow. Prism hides a return/next/break operand inside an
# ArgumentsNode the walker did not model, so EVERY valued return/next/break was
# refused as the bare node kind "ArgumentsNode" -- a bug, not a design limit,
# since Crystal's return/next/break take the same value. The same context gap is
# closed for `case`, `unless`, `while` and `until` in value position (all are
# expressions in Crystal, and while/until answer their break value like Ruby).
expect_agree "p25_return_value" 'def f(n)
  return n if n < 2
  f(n - 1) + f(n - 2)
end
p [0, 1, 5, 10].map { |i| f(i) }'

expect_agree "p25_next_break_value" 'p [1, 2, 3].map { |x| next x * 10 if x == 2; x }
p [1, 2, 3].each { |x| break x if x == 2 }'

expect_agree "p25_case_value" 'a = 2
p(case a
  when 1 then :one
  when 2, 3 then :few
  else :many
  end)'

expect_agree "p25_unless_else_value" 'x = 2
p(unless x > 1
  "small"
else
  "big"
end)'

# A multiline control-flow form in the middle of an argument list is parenthesized:
# each form ends with `end\n`, so the NEXT argument's comma would start a new line,
# which Crystal's parser reads as a closed call. The emitter splits `case` across
# lines whenever a `when` body is more than one line, so the emitted
# `p(case ... end, case ... end)` failed at the comma (`expecting token ')'`).
expect_agree "p25_ctl_in_arglist" 'p(case :ab when Symbol then 1 else 2 end, case 1.5 when Float then 10 else 20 end)'

expect_agree "p25_while_break_value" 'n = 0
r = while true
  n += 1
  break "stopped at #{n}" if n == 3
end
p r'

# A multi-value return/next/break answers an Array in Ruby but a Tuple in Crystal,
# so it is refused by name rather than emitted as the wrong shape.
expect_refuse "a return/next/break with multiple values" 'def f; return 1, 2; end
p f'

# Ruby's `loop` catches StopIteration and answers its result, so `loop { e.next }`
# ends when the Enumerator runs out. Crystal's Iterator#next answers a Stop value
# instead of raising, so the same source never terminates -- refused rather than
# emitted as a hang. (`e.next` outside a loop is fine: nothing observes the raise.)
expect_refuse "Enumerator#next" 'e = [1, 2].each
p loop { e.next }'

# R2: the container rung. A value-position EMPTY literal emits the boxed
# spelling (Array(SpValue) / Hash(SpValue, SpValue)), and what flows through it
# -- pushes, index stores, method boundaries -- boxes the same way, so wide
# container flows survive the method boundary the C backend pinned by
# back-propagation instead. The hash wedge pins its key/value types from the
# first store (K) and the Hash.new default (V), so a later store of another
# element type is refused rather than silently retyped; heterogeneous VALUES
# widen in a later step.
expect_agree "r2_boxed_literal_flows" 'a = []
a << 1
a << "x"
a << :k
p a
b = {}
b["s"] = 1
b["t"] = 2
p b'

# R2: Ruby answers nil for pop/shift/first/last/max/min on an empty array;
# Crystal raises (EmptyEnumerableError for max/min, EmptyError for pop/first).
# Every one is rewritten onto a runtime helper that restores Ruby's nil answer.
expect_agree "r2_empty_true_nil_answers" 'a = [3, 1, 2]
a.pop
p a
p [].pop
p [].shift
p [5].min
p [7].max
p [].first
p [].last'

# R2: a Ruby index store grows a short boxed array with nils, counts a negative
# index from the end, and raises IndexError with Ruby's exact message below
# -len (and `minimum: 0` -- never `-0` -- on an empty one).
expect_agree "r2_index_store_grows" 'a = []
a[2] = 9
p a
a[-1] = 7
p a
begin
  a[-9] = 0
rescue IndexError => e
  p e.message
end
d = []
begin
  d[-1] = 1
rescue IndexError => e
  p e.message
end'

# R2: a pinned ivar container agrees between the decl annotation and the empty
# literal init (the analyzer narrows @l to an object array from the stores, but
# the init emits the boxed spelling), stores grow like the local form, and a
# method whose every return path answers a container ELEMENT hands the caller
# an SpValue, so a call on the result dispatches through the boxed seam.
expect_agree "r2_ivar_element_boundary" 'class C
  def initialize = @l = []
  def add(x) = @l[0] = x
  def get = @l[0]
end
c = C.new
c.add(5)
p c.get'

# R2: a zip pair is a two-element ARRAY in Ruby and a Tuple in Crystal; a boxed
# container must store the Ruby shape, so the Tuple wrapper converts to an array
# (class Tuple cannot be reopened).
expect_agree "r2_tuple_pairs_boxed" 'a = [[1, 2]].zip(["x"])
p a'

# Ruby's Hash.new(default) is refused in VALUE position (Crystal cannot infer
# the key type there; only a first-binding local is pinned concretely): the
# refusal names the construct and the rung does not fake a default-hash shape.
expect_refuse "Hash.new(default) in value position" 'def mk; Hash.new(0); end
p mk'

# Ruby's ancestry puts a class's included modules between it and its
# superclass, and a module's own includes behind it; Crystal's `include` gives
# the same order, so a `super` in an overriding method reaches the module's
# method verbatim. Crystal would only BUILD an unprovable chain lazily, so the
# emitter proves the target before emitting.  A `super` in a module mixed into
# nothing is Ruby's run-time NoMethodError and is emitted as that raise.
expect_agree "super_into_included_module" 'module Greet
  def hi = "hi"
  def shout(x) = x.upcase
end
class C
  include Greet
  def hi = "[" + super + "]"
  def shout(x) = "<" + super + ">"
end
module M1; def tag = "M1"; end
module M2; def tag = "M2(" + super + ")"; end
class F
  include M1
  include M2
  def tag = "F[" + super + "]"
end
class E
  def orphan = super
end
puts C.new.hi, C.new.shout("yo")
puts F.new.tag
begin
  E.new.orphan
rescue => e
  puts "#{e.class}: #{e.message}"
end' "include ::Greet|super"

# ---- DIVERGE: emitted, but differs from CRuby on a known edge ----------------
# A case lands here when it emits and differs from CRuby on a gap the backend
# has never modelled: it is pinned as a known divergence rather than left as a
# silent wrong answer, and the ledger prints a NOTE when one starts agreeing,
# telling us to promote it to expect_agree. Both cases this section pinned have
# since been closed by a rung and promoted (measured byte-identical 2026-11-15),
# so the ledger pins no divergence today; expect_diverge stays for the next one.

# Ruby's Hash#each yields the pair as a two-element Array when the block takes a
# single parameter (`h.map { |pair| pair }` -> ["x", 1]); Crystal's Hash#each
# yields a Tuple ({"x", 1}). The pair-yielding iterators now destructure that
# Tuple and rebuild the Ruby Array at the top of a one-parameter block, so the
# pair renders Ruby's way. Pinned as a divergence at P25.0; measured agreeing
# 2026-11-15; promoted.
expect_agree "p25_hash_pair_is_array" 'h = { "x" => 1, "y" => 2 }
p h.map { |pair| pair.inspect }'

# Ruby has TrueClass and FalseClass and Crystal has one Bool, so `TrueClass === x`
# and `FalseClass === x` are emitted as the EXACT tests (`b == true`,
# `f == false`) instead of Crystal's `Bool === x`, which is true for either.
# Pinned as a divergence at P25.0; measured agreeing 2026-11-15; promoted.
expect_agree "p25_bool_class_identity" 'b = true
f = false
p TrueClass === b
p case b when TrueClass then :yes else :no end
p FalseClass === f
p TrueClass === f
p Integer === 5
p Integer === b'

# Ruby's String#[] with an Integer index answers a one-character String; Crystal's
# answers a Char — pinned as a diverge before rung #3. The emitter's String arm
# now routes index reads through sp_str_at (`s[i, 1]`, same out-of-bounds nil),
# so even a boxed index that is sometimes a Range and sometimes an Integer
# answers Ruby's String. Measured agreeing 2026-10-18; promoted.
expect_agree "string_index_char_closed" 'def pick(i) = i.odd? ? (0..1) : 0
p "abcdef"[pick(1)]
p "abcdef"[pick(2)]'

# Ruby's `for` is `COLL.each` with the loop variable bound in the ENCLOSING
# scope: it still exists after the loop (hence the pre-declaration, whose value
# is the collection literal's first element so Crystal's type stays exact) and
# the assignment inside the block names that variable rather than a block-local.
expect_agree "for_in_binds_the_enclosing_local" 'for x in [1, 2]
  p x
end
p x' '.each() do |__spf|x = __spf'

# Several names take the element apart: a literal array of arrays by index
# (sp_masgn_at), a Range's scalar element by Ruby's `a, b = 1` (the first name
# takes it, the rest are nil), and a Hash's pair as Ruby's [key, value] Array.
expect_agree "for_in_multi_target_and_hash" 'for a, b in [[1, 2], [3, 4]]
  p [a, b]
end
for a, b in 1..2
  p [a, b]
end
for kv in {"k" => 1}
  p kv
end' 'sp_masgn_at(__spf'

# Ruby's Time#min is the MINUTE of the hour (Crystal spells it `minute`, and
# Crystal's `min` is Enumerable#min, which a Time does not have), and
# #utc_offset is the offset in whole SECONDS (Crystal spells it `offset`).
expect_agree "time_min_is_the_minute" 't = Time.utc(2026, 5, 16, 9, 30, 15)
p [t.min, t.utc_offset]
p t.min' '.minute'

# Ruby's `retry` in a rescue clause restarts the begin body; Crystal has no
# form for it, so the begin is emitted inside a synthetic loop that catches a
# dedicated raise. The ensure must run ONCE, at the final exit, and a valued
# begin must still answer its body's value (the second and third shapes).
expect_agree "retry_restarts_the_begin" 'n = 0
begin
  n += 1
  raise "x" if n < 3
rescue
  retry if n < 3
ensure
  puts "done #{n}"
end
p n
def pd(v = 5)
  m = 0
  begin
    m += 1
    r = v + 1
    v = 10 if m == 1
    raise "p" if m == 1
    r
  rescue
    retry
  end
end
p pd
p pd(1)' 'SpRetry'

# Ruby's Hash.new(default) in VALUE position -- a method TAIL -- carries its
# default across the call: the def's inferred return type names the variant
# while the body's CALL node is untyped, and a nil-tolerant missing-key read
# must stay the raising `[]` (which consults the default) rather than `[]?`.
expect_agree "hash_new_default_method_tail" 'def mk_s; Hash.new(""); end
def mk_i; Hash.new(0); end
def mk_r; return Hash.new("r"); end
a = mk_s
a["k"] = "v"
p a["k"]
p a["miss"]
p a["miss"].size
b = mk_i
b["n"] = 1
p b["n"]
p b["miss"]
r = mk_r
p r["z"]' 'sp_hash_dflt'

# A top-level `include <Mod>` mixes a program module into Object (Ruby's
# ancestors: Object, the module, Kernel), so a bare call reaches its methods;
# Crystal's own top-level include reproduces that, and the LAST include wins.
# A bare call may also reach a method the module took from a module it includes.
expect_agree "toplevel_include_mixes_module_into_object" 'module A
  def m = "A"
  def only_a = "only A"
end
module B
  def m = "B"
  def only_b = "only B"
end
include A, B
p m
p only_a
p only_b

module IM
  def f(h) = (h || 0).to_i
end
module M
  include IM
  def self.g = "g"
end
include M
p f(3)
p M.g

module Fmt
  module_function
  def hello(n) = "hi " + n
end
include Fmt
p hello("x")' 'include ::A'

# ---- REFUSE: no Crystal counterpart, so refuse cleanly and name it ----------

# A `proc { }`/`Proc.new { }`/`->(..) { }`/`lambda { }` LITERAL bound to a
# local whose every use is a `.call` with the literal's own arity is Crystal's
# `->(...) { }` (the Proc parameter types come from the analyzer's call-site
# inference). Ruby's PROC leniency, a lambda's STRICT arity and the non-local
# `return` keep their refusal.
expect_agree "proc_literal_value" 'f = proc { 42 }; p f.call'
expect_agree "proc_literal_params" 'cb = proc { |a, b| a * 10 + b }; p cb.call(3, 4)'
expect_agree "lambda_literal_value" 'f = -> { 42 }; p f.call'
expect_agree "lambda_literal_params" 'f = ->(a, b) { a * 10 + b }; p f.call(3, 4)'
# A lambda is STRICT: a call with the wrong count is refused by name.
expect_refuse "a lambda/proc" 'f = ->(a, b) { a + b }; p f.call(1)'
# Ruby's PROC leniency (a short call binds nil) has no Crystal Proc form.
expect_refuse "method 'proc' is not in the Crystal subset" 'cb = proc { |a, b| p b }; cb.call(1)'
expect_refuse "method 'eval' is not in the Crystal subset" 'p eval("1+1")'
# `respond_to?(:literal)` on a builtin receiver is folded from CRuby's own
# census (the generated facts rows plus Object's public surface), so it now
# agrees byte-for-byte; the remaining respond_to? refusals are the boxed
# program-override and bare-call shapes the ledger's corpus files keep.
expect_agree "respond_to_literal_builtin" 'p "a".respond_to?(:upcase)'
# `respond_to?(:literal)` on a class or module CONSTANT is the class-object
# twin of the fold above: Class's/Module's public and private surfaces, the
# builtin cmethod census (BAC) and the program's own cmethod chain answer, so
# a module object's `new` is false and a class's private names answer only
# to the literal-true second argument. A core miss the tables cannot decide
# keeps its named refusal.
expect_agree "respond_to_literal_class_object" 'p String.respond_to?(:new), String.respond_to?(:private), String.respond_to?(:private, true), Comparable.respond_to?(:new), Integer.respond_to?(:sqrt)'
# `respond_to?` on a handle the emitter can PROVE is a plain Ruby IO (a pipe
# end, IO.new/open/popen/for_fd/sysopen, $stdout/$stderr/$stdin, or a local
# written from one) answers IO's measured instance surface -- IO's own methods
# plus the Enumerable mixin it includes plus Object's public surface, measured
# name by name on CRuby 4.0.9. io/console is not loaded, so winsize and the
# other console hooks are false as in CRuby; a program that requires the
# library, a program that defines its own respond_to?, and the File/StringIO/
# ARGF receivers that share the analyzer's one TY_IO kind keep their refusal.
expect_agree "respond_to_io_surface" 'r, w = IO.pipe
p r.respond_to?(:gets), r.respond_to?(:winsize), r.respond_to?(:sync)
p r.respond_to?(:to_a), r.respond_to?(:nope), $stdout.respond_to?(:fileno)
r.close
w.close'
# Ruby's IO#gets keeps the terminator unless `chomp:` says otherwise, and an
# EMPTY separator is paragraph mode; Crystal's gets chomps by DEFAULT and its
# gets("") reads the whole stream, so the emitter passes Ruby's truthiness
# through and routes "" to the paragraph helper.
expect_agree "io_gets_chomp_and_paragraph" 'r, w = IO.pipe
w.write("a\r\nb\n\nc\nd")
w.close
p r.gets(chomp: true)
p r.gets(chomp: false)
r.close
r, w = IO.pipe
w.write("a\nb\n\nc\nd")
w.close
p r.gets("")
p r.gets("", chomp: true)
r.close'
# `respond_to?(:literal)` on a rescued exception answers per runtime class: the
# binding is Crystal's catch-all Exception, so a name only some program class
# defines is tested by class, a private name answers only to include_all, and
# Exception's own surface (message) is true for every one of them -- including
# the builtin class a literal raise builds.
expect_agree "respond_to_exception_class" 'class WidgetError < StandardError
  def label; "w"; end
end
class GadgetError < StandardError
  private

  def hidden; "h"; end
end
[GadgetError, WidgetError, RuntimeError].each do |k|
  begin
    raise k, "x"
  rescue StandardError => e
    p [e.respond_to?(:label), e.respond_to?(:hidden),
       e.respond_to?(:hidden, true), e.respond_to?(:message)]
  end
end'
# The regexp backreference globals $&, $1.., $` and $' are read from the same
# per-program backref slot as Regexp.last_match (a program with a gsub/sub/scan
# producer, or a case/when on a Regexp, keeps its refusal), so they agree now.
expect_agree "regexp_backref_globals" 's = "abc"
s =~ /(a)(b)/
p $&, $1, $2, $3'
# Data.define is an immutable value type: the emitted class carries member-wise
# ==/eql?/hash, so two instances built from the same members are equal, as in
# CRuby (a plain Struct.new is a reference type and is translated too).
expect_agree "data_define_value_eq" 'D = Data.define(:a); p D.new(1) == D.new(1)'
# P22: a heterogeneous array whose element is a user object or a stdlib container
# is widened to Array(SpValue) and the element boxed through SpBox; the wrapped
# object's inspect forwards, so the rendering matches CRuby's.
expect_agree "poly_object_array" 'class Foo
  def initialize(n); @n = n; end
  def inspect; "Foo(#{@n})"; end
end
a = []
a << 1
a << Foo.new(2)
p a'

expect_agree "poly_container_array" 'a = []
a << 1
a << [5]
p a'
# P22: an element with no `sp_box` overload -- a Bignum has no Crystal spelling
# here -- keeps the honest refusal rather than emitting a push that cannot
# resolve. The message names the element's kind.
expect_refuse "a heterogeneous array whose element has no boxed representation" 'a = []
a << 1
a << 2**100
p a'
# P22d: `arr.<stage>.with_index` chains. Crystal has no blockless Array#map (a
# build error: "expected to be invoked with a block") and no index-taking
# select/reject/sort_by, so map/each/select/reject are rewritten to Crystal's
# indexed forms. `each.with_index` answers the receiver (Ruby's each return), and
# the blockless pair Enumerator materializes [element, index] Arrays at `.to_a`.
expect_agree "with_index_map" 'p [4, 5].map.with_index(1) { |x, i| x * i }'
expect_agree "with_index_select" 'p((1..5).select.with_index { |v, i| i.even? })'
expect_agree "with_index_each_returns_receiver" 'r = [7, 8].each.with_index { |x, i| x + i }
p r'
expect_agree "with_index_to_a" 'p [10, 20].each.with_index(1).to_a'
expect_agree "sort_by_with_index" 'p ["b", "aa", "a"].sort_by.with_index { |w, i| [w.length, i] }'
# P22e: a widened (poly) instance variable is boxed as SpValue. A read that Ruby
# answers nil before any write does too, and puts/interpolation render the run
# time kind like CRuby.
expect_agree "poly_ivar_stores" 'class C
  def set_int; @x = 42; end
  def set_str; @x = "hi"; end
  def show; puts @x; end
end
c = C.new
c.set_int; c.show
c.set_str; c.show'
expect_agree "poly_ivar_unset_reads_nil" 'class C
  def x; @x; end
  def y_nilp; @y.nil?; end
end
p C.new.x
p C.new.y_nilp'
# P22f: `include M` of a user module is emitted (Crystal mixes its methods in);
# `module_function`/`private` and other declaration-only markers are skipped,
# since the analyzer already captured their effect.
expect_agree "include_user_module" 'module Greet
  def hi; "hi"; end
end
class C
  include Greet
end
p C.new.hi'
expect_agree "module_function" 'module M
  module_function
  def twice(n); n * 2; end
end
p M.twice(3)'
# P22f: a user class named like a Crystal stdlib generic (`Box`) is emitted
# under the collision-free spelling (`Sp_Box`) instead of being refused; the
# program's own values are what the pin checks (printing a bare object embeds
# an address, which no comparison can match).
expect_agree "class_named_box" 'class Box
  def initialize(n); @n = n; end
  def n; @n; end
end
p Box.new(41).n + 1'
# P22g: a method that `yield`s is translated -- the signature declares `(&)` and
# `yield` stays `yield`. A method whose `yield` calls disagree on arity is
# refused (Ruby nil-fills the block params, Crystal infers one arity).
expect_agree "yield_block" 'def twice
  yield 1
  yield 2
end
twice { |x| puts x }'
expect_agree "yield_multi_arg" 'def pair
  yield 10, 20
end
pair { |a, b| p a + b }'
expect_refuse "calls take different numbers of arguments" 'def m
  yield 1, 2
  yield 3
end
m { |a, b| p [a, b] }'
# P21.1: Ruby extends a short array on `a[i] = v`; Crystal's []= raises, so an
# index write whose value disagrees with the pinned element type is refused
# (it would otherwise emit Array(Int64) that the String cannot be stored into).
expect_refuse "an index write whose value type disagrees" 'a = []
a << 1
a[0] = "x"
p a'

# P22o: a subclass inherits the emitted superclass, so a call that resolves to a
# superclass def (or an inherited attr reader) translates. P22p: `super` (bare
# and with args) translates when the superclass really defines the method and
# the arity matches; a `super` to a missing parent method or with a mismatched
# argument count is refused (Ruby raises NoMethodError/ArgumentError, but the
# emitted Crystal would be a build error, so the refusal names the line).
expect_agree "super_bare_noargs" 'class Base
  def initialize(x)
    @x = x
  end
  def show
    "b:#{@x}"
  end
end
class Derived < Base
  def initialize(x)
    super
    @y = x * 2
  end
end
puts Derived.new(3).show'
expect_agree "super_with_args" 'class Base
  def initialize(x)
    @x = x
  end
end
class Derived < Base
  def initialize(x, y)
    super(y)
    @z = x + y
  end
  def show
    "d:#{@x}/#{@z}"
  end
end
puts Derived.new(1, 2).show'
expect_agree "inherited_reader" 'class Base
  attr_reader :x
  def initialize(v)
    @x = v
  end
end
class Child < Base
end
puts Child.new(7).x'
expect_refuse "no superclass of 'Derived' defines 'm'" 'class Base
end
class Derived < Base
  def m
    super
  end
end
puts Derived.new.m'
expect_refuse "argument count does not match the superclass method" 'class Base
  def m(a)
    a
  end
end
class Derived < Base
  def m
    super(1, 2)
  end
end
puts Derived.new.m'

# P23: only `$!` is in the global subset. Another global read is refused by name
# (Ruby would answer nil), and `$!` is read-only in Ruby, so even a write to it
# is refused rather than emitted with different semantics.
# `$x` reads/writes now translate (one SpGlob class property each); the shapes
# still outside the subset are the compound assignments other than `||=`.
expect_refuse "an assignment to the global variable '\$x'" '$x &&= 1'
expect_refuse "an assignment to \$! (it is read-only in Ruby)" '$! = nil'

# ---- DIVERGE: emitted, but differs from CRuby on a known edge ---------------

# P23: `$!` held the exception object while Crystal's Exception#inspect spelled
# `#<ArgumentError:x>` where CRuby spells `#<ArgumentError: x>`. Rung #3's
# prelude reopen of Exception#inspect reproduces Ruby's shape (space after the
# colon, bare class name on an empty message, quoted-inspect form on a
# multi-line one). Measured agreeing 2026-10-18; promoted.
expect_agree "dollar_bang_inspect" 'begin
  raise ArgumentError, "x"
rescue
  p $!
end'

# P24 pinned Crystal's nil default message as a diverge; the reopened
# Exception#message answers the class name Ruby-wise (`message` reads the same
# fallback Crystal's own to_s uses). The non-String to_s family
# (test_exception_nonstring_message) is a DIFFERENT residual -- Crystal pins
# message : String?. Measured agreeing 2026-10-18; promoted.
expect_agree "default_message_is_class_name" 'class MyErr < StandardError; end
p MyErr.new.message'

# The rest of the reopened renderings, pinned at landing (rung #3): empty
# message prints the bare class name, and a multi-line message switches to the
# quoted form.
expect_agree "exception_inspect_shapes" 'class E1 < StandardError; end
p E1.new("")
p E1.new("l1\nl2")'

# NotImplementedError gives back exactly what was raised; Crystal bakes a
# `Not Implemented: ` prefix into the message at construction. Rescued as
# Exception: Ruby files the class under ScriptError, outside a bare rescue.
expect_agree "not_implemented_message" 'begin
  raise NotImplementedError, "bare"
rescue Exception => e
  p e.message
  p e.to_s
end'

# Range#overlap? is Ruby's interval test: both ranges non-empty and the later
# begin reached by each. An exclusive end does not reach its own bound, a nil
# bound is unbounded, and a compare that fails answers false, not an error.
expect_agree range_overlap '
p((1..5).overlap?(4..9), (1..5).overlap?(5..9), (1...5).overlap?(5..9))
p((1..5).overlap?(6..7), (1..).overlap?(..0), (..0).overlap?(1..))
p((1..5).overlap?(1..5), (0...0).overlap?(0..9), ("a".."z").overlap?("m"..))
p((1.0..5.0).overlap?(5.0..9.0), (1..5).overlap?("m"..))
'

# And an open Range renders its present bound with to_s -- quoted only inside
# inspect, including through interpolation.
expect_agree "open_range_rendering" 'r = ("a"..)
p r.to_s
p r.inspect
p "#{r}"
s = (..5)
p s.to_s
p s.inspect'

# ---- E8 first arms, pinned at landing (2026-10-18) ---------------------------

# Ruby's +@ is Object identity (String#+@ returns self, even frozen); Crystal
# defines no unary plus at all, so `+x` emits as plain x.
expect_agree "unary_plus_is_identity" 's = "y"
p +s
p +"lit"
p (+s).upcase
p 5 + 2'

# `[]` on a String#match result: Crystal types the match MatchData | Nil and
# raises on any read; Ruby only errors when the match actually failed, so the
# emitter consumes the nil at the read (m[0] builds, and an unmatched group
# still answers nil). Other faces (begin/size) still want the same wrapper --
# that extension is logged with the E8 screening.
expect_agree "matchdata_index_reads" 'm = "aaab".match(/(a+)(z)?/)
p m[0]
p m[1]
p m[2]
p "aaab".match(/x/) || :no'

# The rendering half of the same family: Ruby prints a MatchData as
# `#<MatchData "whole" x:"named" 2:"tagged">` (unmatched groups print nil) and
# quotes only non-identifier Symbols -- operator names like :+@ print bare.
expect_agree "symbol_and_match_inspect" 'p :+@
p :-@
p :foo?
p :"a b"
p :@x
m = "foobar".match(/(?<x>o+)b(?<y>[a-z]+)/)
p m
n = "ab".match(/(c)?(b)/)
p n'

# A pinned ivar container (empty literal in initialize, stores in methods)
# boxes on store exactly like a pinned local, and prints back unboxed.
expect_agree "ivar_boxed_push" 'class Rec
  def initialize
    @a = []
    @h = {}
  end
  def run
    @a << 1
    @a << "x"
    @h["k"] = :sym
    p @a
    p @h["k"]
  end
end
Rec.new.run'

# The two builtin ACCUMULATOR shapes: the memo an each_with_object or a seeded
# reduce carries is the seed's boxed container, so a push or index write onto it
# inside the block boxes. The analyzer rewrites these builtins into synthesized
# `__enum_...` helpers that move the receiver to argument 0, so the seed is
# argument 1 there -- the pin pre-pass accounts for both spellings.
# Ruby's `concat` takes any number of arguments and answers the receiver, while
# Crystal's SpStr#concat and Array#concat take one: the multi-argument form is
# folded into a chain of one-argument calls.
expect_agree "concat_multi_argument" 'p [1].concat([2], [3])
s = +"a"; p s.concat("b", "c"), s'
# Array#assoc/#rassoc match the first/second element of each pair; Crystal has
# no pair search, so the emitted helper walks the receiver and compares the
# pair's own element (a like-typed pair and a mixed one both work).
expect_agree "array_assoc_rassoc" 'p [[1, 2], [3, 4]].assoc(3)
p [[1, 2], [3, 4]].rassoc(2)
p [[1, 2], [3, 4]].assoc(9)
p [["a", 1], ["b", 2]].assoc("b")
p [["a", 1], ["b", 2]].rassoc(1)
def assoc_of(pairs, key) = pairs.assoc(key)
p assoc_of([[10, 100], [20, 200]], 20)'
expect_agree "each_with_object_accumulator" 'p({a: 1}.each_with_object([]) { |x, a| a << x })
p({a: 1, b: 2}.each_with_object({}) { |x, a| a[x[0]] = x[1] })
r = [2, 3].each_with_object([1]) { |e, acc| acc << e * 10 }
p r
p [1, 2].inject([]) { |acc, x| acc << x }'

# A call carrying a `do ... end` block as an ARGUMENT to another call: Crystal
# binds a `do` block to the OUTERMOST open call, so `p(h.delete("z") do ... end,
# ...)` attached the block to `p` and then rejected the comma. The emitter
# parenthesizes the block-call argument (the same shape it already wraps in
# operand position), which binds the block to `delete` and parses.
expect_agree "block_call_as_argument" 'h = { "a" => 1, "b" => 2 }
p h.delete("a") { |k| "no #{k}" }
p h.delete("z") { |k| "no #{k}" }
p h.delete("z") { |k| k.size }, h.delete("b") { 9 } + 1
s = { "a" => 1.5 }
p s.delete("z") { nil }, s.delete("a") { nil }'

# `recv[k] ||= v` on a USER class defining [] and [=] desugars to
# `recv[k] || (recv[k] = v)`. Crystal parses `a || b = v` as `(a || b) = v` and
# rejects it, so the assignment operand is parenthesized. The left read comes
# back as a BOXED SpValue from the user's `[]`; a boxed nil is truthy in Crystal,
# so the lowering asks the runtime's sp_or/sp_and rather than the language's
# `||`/`&&`. A widened hash's miss is the boxed nil, not Crystal's KeyError.
expect_agree "or_write_user_receiver" 'class Registry
  def initialize = @h = {}
  def [](k) = @h[k]
  def []=(k, v)
    @h[k] = v
  end
end
r = Registry.new
r[:a] ||= 1
p r[:a]
p(r[:b] ||= "first")
r[:a] += 10
p r[:a]
r[:b] &&= "and"
p r[:b]
r[:none] &&= "never"
p r[:none]
class Counter
  def initialize = @reg = Registry.new
  def hit(k) = @reg[k] ||= 0
  def bump(k) = (@reg[k] += 1)
end
c = Counter.new
c.hit(:x)
p c.bump(:x), c.bump(:x)'

# Ruby's Hash#[] answers nil for a missing key; a widened hash holds SpValue, so
# a nil-intolerant read coalesces Crystal's `[]?` miss to the BOXED nil, keeping
# the result SpValue (no downstream type widens).
expect_agree "widened_hash_miss_is_nil" 'h = {}
h[:a] = 1
p h[:z]
p(h[:z] == nil)
p h[:a]'

# A conditional whose LEFT is a known-truthy/falsy LITERAL folds at emission
# (`true && x` is x, `nil || x` is x). Crystal keeps the left's type in the
# `&&`/`||` union (`true && []` is `Bool | Array(SpValue)`), so an unfolded
# conditional empty literal could not be pushed onto or indexed. The local
# binding is also pinned to the boxed container, so its later stores box, and a
# value-position `each` on the naked container wraps in `tap` to answer the
# receiver as Ruby does.
expect_agree "cond_empty_literal" 'r = true && []
r << 1
h = true && {}
h["k"] = 1
p r, h
p((true && []).size)
p((true && []).each { |x| x })
p((nil || []).size)
p(1 && [2])
p(false || [3])'

# A bare `Hash.new` / `Array.new` in value position (a conditional arm, an
# argument, a return) has no store for the decl wedge to read the element type
# from, so it emits the boxed empty container -- the same spelling a bare `{}` /
# `[]` emits. Assigned to a first-binding local the wedge pins it concretely, so
# this pin exercises only the value positions the wedge never sees.
expect_agree "empty_new_value_position" 'c = true
z = c ? Hash.new : Array.new
p z
x = [1, 2].empty? ? {} : []
p x
def pick(f) = f ? Hash.new : Array.new
p pick(true), pick(false)'

# A parameter some call site hands nil (LocalVar.nullable_int) annotates as
# Crystal's `Int64?`; a plain `Int64` was a hard call-site build error. The body
# keeps the analyzer's Int/Float slot, and nilability reaches the uses.
expect_agree "nullable_int_param" 'def g(f)
  f || {}
end
p g(nil)
p g(1)'

# E8 BUILDFAIL long-tail arms (2026-10-18): each is a shape whose emitted
# Crystal was a parse/build error, so the pin asserts the translation now both
# builds and agrees.

# Crystal defines no unary plus and no bare `:+@`/`:-@` symbol spelling, and it
# spells a unary-minus method `-` (not `-@`). A program-defined `+@`/`-@` is
# emitted under those names and dispatched by the same rename at every call
# site, including the boxed dynamic-dispatch arm.
expect_agree "unary_operator_method_defs" 'class M
  attr_reader :c
  def initialize(c) = @c = c
  def -@ = M.new(-@c)
  def +@ = M.new(@c)
end
p ((-M.new(5)).c)
p ((+M.new(7)).c)
p ((-(-M.new(9))).c)'

# Ruby prints a symbol bare for an identifier, a variable sigil, a constant, a
# name with a ?/!/= suffix, and every operator name -- incl. the unary +@/-@
# and the backtick. Crystal's own Symbol#inspect quotes the names it cannot
# spell bare (`:"+@"`, and `:"foo?"` for the suffixed forms), so the runtime
# reopen reproduces Ruby's bare-vs-quoted rule; a non-bare name stays quoted.
expect_agree "symbol_inspect_bare_and_quoted" 'p :abc
p :Foo
p :@iv
p :@@cv
p :$g
p :foo?
p :bar!
p :baz=
p :+
p :+@
p :-@
p :[]
p :`
p :"a b"
p :"1x"
p :""
p [:"a b", :ok, :+, :"with space"]'

# A string INDEX read was a Char in Crystal and a 1-character String in Ruby
# until rung #3 routed the emitter's String arm through sp_str_at; the encoding
# note that used to ride this diverge (File.binread bytes) is moot since
# `.encoding` stays refused. Measured agreeing 2026-10-18; promoted.
expect_agree "string_index_read" 'p "abc"[0]'

# Ruby's split YIELDS every piece and ANSWERS the receiver; Crystal's split
# builds the array and its `each` answers nil, so the block form binds the
# subject once and answers it. The String-separator and whitespace forms did
# that already; the REGEXP-separator arm dropped the block altogether (the block
# ran zero times and the call answered the array) and the union-receiver `case`
# form answered the array too. A block that can `break` keeps the array's
# spelling, because Ruby answers the BREAK value there.
expect_agree "split_block_answers_receiver" 's = "a,b,c"
r = s.split(/,/) { |f| print f, "|" }
puts
p r, r.class
p s.split(/,/, 2) { |f| print f.upcase, " " }
puts
u = [s, 7][0]
p u.split(/,/) { |f| print "u", f }
puts' '__spsb|.each'

# .each answers the receiver again (P22u rewrites a self-returning iterator to
# `recv.tap { |r| r.each { ... } }`, so the call is chainable); pinned as a
# diverge here before P22u landed. Measured agreeing with CRuby 2026-10-17,
# before and after the third upstream merge -- promoted to expect_agree.
expect_agree "each_returns_nil" 'p [1,2].each { }'

# .class renders Ruby's class names through the runtime name shim, so a Hash
# literal's class prints `Hash`, not `Hash(String, Int32)`; pinned as a diverge
# before the shim landed. Measured agreeing 2026-10-17, pre- and post-merge --
# promoted to expect_agree.
expect_agree "param_type_name" 'p({a: 1}.class)'

# Struct#to_h is translated to a real Hash, and the emitted Hash#inspect shim
# renders symbol keys with CRuby's spelling ({a: 1}, not {:a => 1}).
expect_agree "struct_to_h_print" 'P = Struct.new(:a); p P.new(1).to_h'

# An unknown member NAME: Ruby raises NameError; the emitter now defines a
# NameError class for its Struct [] path, so the rescued class name agrees too.
expect_agree "struct_member_name_error" 'P = Struct.new(:a)
p(begin; P.new(1)[:zz]; rescue => e; e.class; end)'

# Statement-position GC.start rewrites to GC.collect: "collect now" in both,
# and neither language prints anything (a USED GC.start stays refused -- see
# the refusal ledger).
expect_agree "gc_start_statement" 'GC.start
p :alive'

# A MatchData's INSPECT: Ruby renders `#<MatchData "b">`, Crystal renders
# `Regex::MatchData("b")` (to_s agrees -- it is the bare match). Surfaced when
# rung #2 let a GC-stress program build past its GC.start refusal and inspect
# match results held in containers. The runtime's MatchData#inspect reopen now
# reproduces CRuby's `#<MatchData "b">` spelling, so this agrees.
expect_agree "matchdata_inspect_format" \
  'm = "ab".match(/b/)
p [m]
p m.inspect'

# E8 round 4 (2026-10-19): the receiver-pin question is asked in ONE place, so a
# value that EMITS the boxed carrier is treated as one everywhere -- including
# the forms no decl wedge could see: a module constant whose own initializer is
# an empty container, a getter (written or attr-generated) that answers one, and
# a second name bound to an already-boxed container.

# `LOG = []` inside a module emits `LOG = Array(SpValue).new`, so a read of LOG
# IS that boxed Array(SpValue): appends box, and the container prints unboxed
# like Ruby's. The same rule as a pinned local or ivar, reached through the
# constant's initializer rather than a declaration.
expect_agree "module_const_boxed_push" 'module Log
  ITEMS = []
  def self.add(x)
    ITEMS << x
    ITEMS.size
  end
end
p Log.add("a")
p Log.add(2)
p Log::ITEMS'

# The hash form of the same rule: a constant accumulator tally reads back through
# `[]?` (Ruby's nil-on-miss) and stores box both key and value.
expect_agree "module_const_boxed_tally" 'module Tally
  COUNTS = {}
  def self.bump(k)
    COUNTS[k] = (COUNTS[k] || 0) + 1
    COUNTS.size
  end
end
p Tally.bump(:a)
p Tally.bump(:a)
p Tally.bump(:b)
p Tally::COUNTS'

# `M.const_get(:X)` on a named program module folds to the constant the module
# (or its ancestors, or Object) defines, and a literal name the module does not
# hold raises Ruby's NameError with Ruby's text -- the receiver's path for a
# valid name, "wrong constant name" for a name that is not a constant name, and
# no prefix for Object.
expect_agree "const_get_literal_named_module" 'module M
  X = 7
  NAME = "spinel"
  module N
    Z = 1
  end
end
begin; M.const_get(:Missing); rescue => e; puts "#{e.class}: #{e.message}"; end
begin; M.const_get(:lower); rescue => e; puts "#{e.class}: #{e.message}"; end
begin; Object.const_get(:Nope); rescue => e; puts "#{e.class}: #{e.message}"; end
begin; M::N.const_get(:Missing); rescue => e; puts "#{e.class}: #{e.message}"; end
p Object.const_get(:M)::NAME, M::N.const_get(:Z)'

# An attr getter is emitted as `def arr; @arr; end`, so `arr << "a"` in the
# initializer stores into the boxed container the ivar's pin chose. readers[] is
# what makes the call answer the ivar's nature (a def'd getter is caught by the
# return-path scan instead).
expect_agree "attr_reader_boxed_push" 'class C
  attr_reader :arr
  attr_accessor :mix
  def initialize
    @arr = []
    @mix = []
    arr << "a"
    arr << "b"
    mix << 1
    mix << "s"
  end
end
c = C.new
p c.arr
p c.mix'

# A method whose every return path answers the container (`def items; []; end`)
# hands the caller the naked carrier, so a push or index write onto the RESULT
# boxes exactly as onto the literal the method returns.
expect_agree "getter_answers_boxed_container" 'class A
  def items
    []
  end
  def self.defaults
    {}
  end
end
a = A.new.items
a << 5
p a
h = A.defaults
h["k"] = 1
p h
p A.new.items.size'

# A second name bound to a boxed container carries it: `y = x` gives y the
# Array(SpValue)/Hash(SpValue, SpValue) the emitted line creates, so stores
# through either name box, and an ivar alias is pinned the same way.
expect_agree "boxed_container_alias_binding" 'x = {}
y = x
y[:a] = 1
x["b"] = 2
p x

class T
  attr_reader :rows
  def initialize
    @rows = []
    @view = @rows
  end
  def add(v)
    @view << v
  end
end
t = T.new
t.add(1)
t.add("z")
p t.rows'

# A blockless `coll.each_cons(n)` / `coll.each_slice(n)` is an Enumerable whose
# every step is ONE window Array. Crystal's own each_cons/each_slice hand the
# block that same single Array, so a `|a, b|` block needs the splat desugar
# rather than two parameters, and Ruby runs its steps EAGERLY where Crystal's
# Iterator chain stays lazy: the source is materialized when it is already an
# in-memory collection, the consumer's answer when it is not (an unbounded
# source has to stay lazy -- `first(3)` on an endless Range answers, it must not
# hang on a slice of everything).
expect_agree "window_each_cons_arity" 'p [1, 2, 3, 4].each_cons(2).map { |a, b| a + b }'

expect_agree "window_each_slice_lazy_source" 'p (1..6).each_slice(2).map { |s| s.sum }'

expect_agree "window_each_slice_endless_first" 'p (1..).each_slice(2).first(3)'

# Pairing a window Enumerator: Crystal spells the pairing of a materialized
# window `each_with_index` and of a lazy one `with_index`, and either way the
# {window, index} Tuples become Ruby's pair Arrays at the terminal.
expect_agree "window_with_index_pairing" 'p [10, 20, 30].each_cons(2).with_index(1).map { |pair, i| [pair, i] }
p [10, 20, 30].each_cons(2).with_index.map { |pair, i| pair[1] }'

# Two residuals of the same family, pinned so a future pass hears when one
# closes: a Hash window's elements are pair ARRAYS in Ruby and pair TUPLES in
# Crystal, and a short last slice leaves Ruby's spare block params nil where
# Crystal's multi-assign over the short Array raises.
expect_agree "window_hash_pair_elements" \
  'p({ :a => 1, :b => 2 }.each_slice(2).to_a)'

# Ruby nil-fills a block parameter a short last slice does not provide; the
# emitter's nil-safe `sp_masgn_at` row (iteration 268) covers each_slice, so the
# case now agrees -- the old divergence pin was stale and the gate asked for it
# to be promoted on every run.
expect_agree "window_short_last_slice" \
  'p [1, 2, 3, 4, 5].each_slice(2).map { |a, b| a }'

# Upstream's counting-iterator desugar splices a block-on-with_index over a
# string-iterator call (`"ab".each_char.with_index { }`, the source no variable
# to read again) into the synthesized call `__enumw_str_chars_with_index(str,
# off)`. The emitter rebuilds the walk over `tap` -- the only spelling that
# answers the String the Ruby call answers while evaluating the source once --
# as the ARRAY of Strings (`chars.map(&.to_s)`, Crystal's own chars yields
# Char), with `lines(chomp: false)` because Ruby's each_line keeps the newline.
# Pinned for the pair block, the offset and the unchomped lines.
expect_agree "str_walk_splice_with_index" '"abc".each_char.with_index { |c, i| print "#{i}#{c}" }
puts
p("xy".each_char.with_index(10) { |c, i| })
"1\n2\n".each_line.with_index { |l, i| print "#{i}:#{l}|" }
puts'

# The same splice for a block that BREAKS answers the break's value through the
# call's own break wrapper -- which `tap` cannot answer -- so it stays a named
# refusal rather than shipping a build error or, worse, a silent wrong value.
expect_refuse 'a compiler-synthesized helper call (`__enumw_str_chars_with_index`)' \
  'p "ab".each_char.with_index { |c, i| break c }'

# Pure spelling gaps closed in the BUILDFAIL sweep (2026-10-20). Each Crystal
# name either does not exist or has a different arity/shape than Ruby's; the
# emitter now maps the gated shape and these pins check the answer, not just
# that the program compiles.
expect_agree "hash_each_pair_block" 'h = { a: 1, b: 2 }
h.each_pair { |k, v| p [k, v] }'

expect_agree "hash_store_alias" 'h = {}
p h.store(:k, 1)
p h.store(:j, 2) { raise "block must not run" }
p h'

expect_agree "hash_update_no_block" 'h = { a: 1 }
p h.update({ b: 2 })
p h'

expect_agree "warn_rendering" 'warn ["a", ["b", "c"]]
warn nil
warn({ a: 1 })
warn 1.5'

expect_agree "integer_truncate" 'p 3.truncate, (-3).truncate'

expect_agree "string_new_copy" 'p String.new("a")'

expect_agree "array_zip_no_args" 'p [1, 2].zip
p [].zip'

expect_agree "array_take" 'p [1, 2, 3].take(2)
p [1, 2, 3].take(0)
p [1, 2, 3].take(9)'

expect_agree "string_at_out_of_bounds" 'p "abc"[10]
p "abc"[-10]'

expect_agree "string_start_end_many" 'p "abc".start_with?("x", "a")
p "abc".end_with?("x", "c")
p "abc".start_with?'

expect_agree "io_print_no_args" 'STDOUT.print
STDOUT.puts "after"'

expect_agree "io_read_write_count" 'path = "/tmp/spinel_crystal_io_#{Process.pid}"
File.write(path, "ABCDE")
f = File.open(path)
p f.read(2)
p f.read(9)
p f.read(0)
p f.read
f.close
f = File.open(path, "w")
p f.write("abc")
f.close
p File.read(path)
File.delete(path)'

expect_agree "range_last_count" 'p (1..5).last(2)
p ("a".."e").last(2)
p ((1..5).last(-1) rescue $!.class)'

expect_agree "hash_merge_empty_arg" 'h = { a: 1 }
p h.merge!({})
p h'

expect_agree "file_delete_many" 'a = "/tmp/spinel_crystal_del_a_#{Process.pid}"
b = "/tmp/spinel_crystal_del_b_#{Process.pid}"
File.write(a, "a")
File.write(b, "b")
p File.delete(a, b)
p File.exist?(a), File.exist?(b)'

expect_agree "int_upto_downto_float" 'p 1.upto(3.5).to_a
p 4.downto(1.5).to_a
p 1.upto(-0.5).to_a
p 4.downto(4.5).to_a'

expect_agree "mutable_string_local_alias" 's = +"a"
t = s
t << "b"
p s, t'

expect_agree "mutable_string_hash_value" 'h = { k: +"h" }
h.each_value { |x| x << "!" }
p h'

expect_agree "mutable_string_array_value" 'a = [+"q"]
a.each { |x| x << "z" }
p a'

# Ruby's `Array#delete(obj) { |x| }` hands the not-found block the ARGUMENT
# object, so a block that mutates its parameter mutates that String. The emitted
# call keeps the mutable handle (`SpStr.wrap` of the literal -- the one argument
# shape nothing else can hold) and the helper compares an element to it BY
# CONTENT, Ruby's `element == argument` for a String. A hit never runs the block.
expect_agree "delete_block_gets_argument" 'a = ["x"]
p a.delete("q") { |v| v << "!" }
p a
b = %w[ann bob]
p b.delete("bob") { |n| n << "?" }
p b' 'sp_arr_delete_s|SpStr.wrap'

expect_agree "mutable_string_render" 'p +"x"
puts +"x"
p "#{+"y"}"'

# An index write through a READER of a mutable-String ivar: the slot is the
# union `String | SpStr` and the reader hands out the object it stores, so the
# store dispatches on `is_a?(SpStr)` at run time and reaches the ivar -- and
# every alias taken from the reader beforehand. Ruby's bounds check for the
# integer index names the ORIGINAL index; the (start, length) pair and the
# String key keep the same handle.
expect_agree "mutable_string_reader_index_write" 'class C
  attr_reader :name
  def initialize
    @name = +"ab"
  end
end
c = C.new
x = c.name
c.name[0] = "X"
p x, c.name
c.name[1, 1] = "z"
p x
p(c.name["z"] = "Q")
p x.equal?(c.name), x'

# The same store in STATEMENT position, where the answer is discarded. The
# String-key and Range forms on the union receiver have no Crystal []= at all
# (the call resolves on the union and String has no such method), so they take
# the helper there too; a DEFINITE handle -- a mutable local -- keeps its native
# spelling, and both names still see one mutated object.
expect_agree "mutable_string_statement_index_write" 'class C
  attr_reader :name
  def initialize
    @name = +"hello"
  end
end
c = C.new
x = c.name
c.name["el"] = "IP"
p x, c.name
c.name[0..1] = "HH"
p x, x.equal?(c.name)
s = +"ab"
s["a"] = "Z"
p s'

# `dup` into a MUTABLE copy, on a receiver the analyzer leaves polymorphic. When
# every value that can reach the parameter is a String, the emitted method is
# specialized to a String and the copy is the mutable buffer, so the store is
# visible through the copy (CRuby's String#dup answer).
expect_agree "dup_poly_param_all_string_sources" 'def f(word)
  c = word.dup
  c[0] = "z"
  c
end
def wrap(s) = f(s)
p f("hot")
p wrap("ice")'

# Ruby renders a NoMethodError's RECEIVER by value -- `for nil`, `for true`,
# `for an instance of Integer` -- and the emitter's missing-method arms reach
# that through one helper (CRuby's answer is observable here because a top-level
# `raise` of a builtin exception is caught by `rescue Exception`; the message
# text itself is what is pinned).
expect_agree "nometh_receiver_value_rendering" 'begin
  v = [1, "a", nil, true][2]
  v.ljust(2)
rescue Exception => e
  puts e.message
end
begin
  w = [1, "a", nil, true][3]
  w.tr("a", "b")
rescue Exception => e
  puts e.message
end' 'def sp_nmethod_recv_name(x) : String|for #{sp_nmethod_recv_name(s)}'

# And when a call site hands the same parameter an Array, `.to_s` would render
# the array and print its inspect text out of the copy (`"v]"`): that shape is
# refused by name instead of answering a String the program never had.
expect_refuse "a call on a polymorphic parameter" 'def store(src)
  copy = src.dup
  copy[0] = "v"
  copy
end
p store([])
p store(["a", "b"])'

# Ruby's Float scan, not Crystal's: the words "inf"/"nan" answer 0.0, an
# underscore must sit between two digits, a "." is read only when a digit or a
# whole exponent follows it, and an overflow answers +-Infinity where Crystal's
# to_f64 raises (and its underflow answers 0.0 with the sign kept).
expect_agree "string_to_f_scan" 'p "inf".to_f
p "-Infinity".to_f
p "nan".to_f
p "1__0.5".to_f
p "1_0.5".to_f
p "_1.5".to_f
p "1.e5".to_f
p "1.e".to_f
p "1e999".to_f
p "-1e999".to_f
p "1e-999".to_f
p "3.2.4".to_f
p "  2.5  ".to_f
p "1.5e1_0".to_f
p "0x1.8p1".to_f'

# Ruby's Float#round rounds the SHORTEST DECIMAL with ties away from zero;
# Crystal rounds the exact binary value (1.005.round(2) is 1.0 there) and
# defaults to banker's rounding (2.5.round is 2). sp_flt_dec models Ruby.
expect_agree "float_decimal_round" 'p 1.005.round(2)
p 2.5.round
p 0.05.round(1)
p 2.675.round(2)
p 0.5.round(0)
p 15.0.round(-1)
p 2500.0.round(-3)
p 2.345.round(2)
p 1.0099.round(2)
p 123.456.round(1)' 'sp_flt_dec'

# Ruby's justify family takes an OPTIONAL pad, so the one-argument form is the
# common one: Crystal's own `center`/`ljust`/`rjust` agree with Ruby on every
# probed width (>= size, < size, negative, multibyte characters), so the
# one-argument call on a definite String goes through the same sp_*_s family
# with a space pad. The width may be a COMPUTED expression, which Crystal must
# still type as Int (the argument is evaluated after the receiver, as in Ruby).
expect_agree "string_justify_one_arg" '$log = []
def w(n) = ($log << :w; n)
s = "hi"
p s.center(9), s.ljust(6), s.rjust(6)
p "日本".center(6)
p s.center(-1)
p "a\0b".center(7).bytes
p s.rjust(begin; $log << :b; w(7); end)
p $log' 'sp_center_s(|sp_ljust_s(|sp_rjust_s('

# The same family with a width the analyzer types Integer but the emitter
# spells BOXED (`h.keys.max` is an SpValue): one generic helper arm converts
# through Ruby's to_int, so the padding still agrees.
expect_agree "string_justify_boxed_width" 'h = {1 => 1, 4 => 1}
w = h.keys.max
p "x".rjust(w), "y".ljust(w), "z".center(w), "ab".rjust(w, "*"), "cd".ljust(w, "-")
p "s".rjust(5), "t".ljust(5, ".")' 'sp_ljust_s(|sp_rjust_s(|sp_center_s('

# Ruby's `&.` answers nil and does not evaluate the call's arguments when the
# receiver is nil.  The boxed-store path wraps the store in `tap` (Ruby answers
# the receiver), which runs for a nil receiver too unless the whole wrap sits
# inside `try`.
expect_agree "safe_nav_push_nil_receiver" 'log = []
n = [nil, [1]][0]
p n&.push((log << :a; 2)), log
a = [1]
p a&.push((log << :b; 2)), a, log
p n&.unshift((log << :c; 3)), log' '.try {'

# The `sp_to_f_any` catch-all raises NoMethodError, and Crystal only resolves
# the constant when a call site INSTANTIATES that generic overload (a boxed or
# union receiver holding a user object).  The class declaration must therefore
# travel with `uses_to_f_any` alone, not only with the other producers.
expect_agree "to_f_catch_all_declares_nomethoderror" 'class Foo; end
r = []
[Foo.new, 2.0].each do |x|
  begin
    r << x.to_f
  rescue => e
    r << e.class.to_s
    r << e.message
  end
end
p r' 'class NoMethodError < NameError'

# A bare call of a method an INCLUDED module defines resolves through Object's
# top-level include, exactly as `cr_user_method_ok_own` already accepts it, so
# the nil-argument scan has to resolve that callee too.  The call site here is
# an out-of-range read of an empty array literal, which the `[]` arm folds to
# Ruby's nil: the parameter must take `?` or the fold hands nil to a definite
# `Int64` annotation and the emitted call cannot compile.
expect_agree "included_module_param_takes_nil" 'module IM
  def f(h)
    M.f(h)
  end
end

module M
  def self.f(h)
    (h || 0.0).to_f
  end

  include IM
end

include M

xs = []
3.times { xs << 5 }
p M.f(xs[0])
p f(xs[0])
ys = []
p f(ys[0])' 'def f(h : Int64?)'

# Ruby's `clone` carries the frozen bit and takes the `freeze:` flag. On a
# value the backend spells as a Crystal builtin (an immediate, a String, an
# Array, a Hash) Crystal's own copy IS Ruby's, so only the flag needs a
# spelling: an immediate cannot be unfrozen (`ArgumentError: can't unfreeze
# <Class>`), and the frozen bit of a clone result is the flag itself, which is
# exact at a direct `frozen?` read.
expect_agree "clone_freeze_flag_on_builtins" 'def t
  yield
rescue => e
  "#{e.class}: #{e.message}"
end
p t { true.clone(freeze: false) }
p t { 5.clone(freeze: false) }
p t { :a.clone(freeze: false) }
p t { nil.clone(freeze: false) }
p "hi".clone(freeze: false).frozen?
p "hi".clone(freeze: true).frozen?
arr = [1, 2]
p arr.clone(freeze: true).frozen?
p arr.clone(freeze: false).frozen?
p arr.clone
p 5.clone, :a.clone, nil.clone' 'can'"'"'t unfreeze'

# A container whose frozen bit COULD be observed (the program mutates some
# container) keeps the refusal: a `clone(freeze: true)` copy would be mutated
# silently where Ruby raises FrozenError.
expect_refuse "method 'clone' is not in the Crystal subset" 'a = [1, 2]
b = a.clone(freeze: true)
b << 3
p b'

# Ruby's IMMEDIATE classes have neither an allocator nor `=~`: `TrueClass.new`,
# `FalseClass.new` and `NilClass.new` raise NoMethodError naming the CLASS (an
# argument is evaluated first), and `true =~ /x/` / `true !~ /x/` raise naming
# `=~` by VALUE ("for true" / "for false"). Crystal spells the constants
# `Bool`/`Nil` and gives Object#=~ a nil answer for any receiver, so the emitter
# spells both raises; NilClass defines both, so `nil !~ /x/` stays true.
expect_agree "immediate_allocators_and_bool_match" 'def t
  yield
rescue => e
  "#{e.class}: #{e.message}"
end
p t { TrueClass.new }
p t { FalseClass.new }
p t { NilClass.new }
p t { TrueClass.new(1) }
p t { true =~ /x/ }
p t { true !~ /x/ }
p t { false !~ /x/ }
p((nil =~ /x/), (nil !~ /x/))
b = true
p t { b !~ /x/ }
'

# A COMPUTED `send`/`public_send` (a name held in a variable) is a run-time
# lookup, so the emitter writes Crystal's `case` over the analyzer's candidate
# arms: a hit calls the method, a miss raises Ruby's NoMethodError, and a name
# that is neither a Symbol nor a String raises Ruby's TypeError. The receiver
# and the arguments are read once each, and `public_send` keeps the program
# object's public surface.
expect_agree "computed_send_name_dispatch" 'class Point
  def initialize(x) = @x = x
  def double = @x * 2
  def via(name) = send(name)
end
pt = Point.new(21)
names = [:double]
p names.map { |m| pt.send(m) }
p pt.send("double")
p pt.send(:double)
p pt.via(:double)
nm = :nope
begin; pt.send(nm); rescue => e; p "#{e.class}: #{e.message}"; end
bad = 1
begin; pt.send(bad); rescue => e; p "#{e.class}: #{e.message}"; end
p pt.public_send(:double)
'

expect_agree "class_ltlt_obj_plain_defs" 'class Widget
  def initialize(n)
    @n = n
  end
  def label
    "w#{@n}"
  end
end
w = Widget.new(1)
class << w
  def label
    "custom-#{super}"
  end
  def extra
    "x"
  end
end
p w.label
p w.extra
p w.class
p w.instance_of?(Widget)
p w.is_a?(Widget)
'

# Ruby's top-level ivar is a slot of the `main` object, ONE slot shared by the
# top-level statements and every top-level def (whose self is main too). The
# emitter puts main's slots on the synthesized SpMain object, typed from the
# analyzer's Toplevel pseudo-class. (A slot the analyzer leaves poly/unknown,
# and one handed the shared-mutable String handle, keep the named refusal.)
expect_agree "toplevel_ivar_is_mains_slot" '@x = 1
def f = @x
p f
p @x
def g
  @y = 5
end
g
p @y
def bump
  @x = @x + 1
end
bump
p @x
@ok = "yes"
p @ok if @ok' 'SP_MAIN.sp_ti'

expect_agree "nested_literal_element_push_widens_both" 'x = (p 0; [[1], [2]])
x[0] << "q"
x << :sym
p x
c = (p 1; [[5], [6]])
c[1] << "s"
p c
g = [[7], [8]]
g[0] << "t"
p g' 'sp_shovel_boxed'

# Ruby's fetch(key) { |k| } on a receiver that may be a Hash or an Array: the
# emitted union has no single `fetch`, so a run-time dispatch answers the stored
# value / the element and calls the block with the KEY / the INDEX on a miss.
# The Hash arm compares keys with Ruby's eql? (class-strict numbers), so a key
# of another kind (a Float, nil, true, an Array) is the miss Ruby sees.
expect_agree "fetch_block_on_union_receiver" 'def pick(n) = n > 0 ? {"a" => 1, :s => 2, 3 => 4} : [10, 20]
x = pick(1)
p(x.fetch(9) { |k| k * 2 })
p(x.fetch(2.5) { |k| k + 1 })
p(x.fetch(3) { |k| k * 2 })
p(x.fetch(nil) { |k| k.inspect })
p(x.fetch(true) { |k| k ? "yes" : "no" })
p(x.fetch([1, 2]) { |k| k.size })
a = pick(0)
p(a.fetch(5) { |i| i * 3 })
p(a.fetch(1) { |i| i * 3 })
p(a.fetch(2.5) { |i| i * 3 })' 'sp_fetch_any'

# Ruby's Regexp IS Crystal's Regex, and there is no Regexp constant: a class
# test is Module#=== (the instance test, never a match), so `Regexp === x`
# spells an `is_a?(Regex)` and `case x when Regexp` spells `when Regex` (which
# narrows the subject in that arm). The constant itself has no value meaning.
expect_agree "regexp_constant_class_test" 'def kind(x)
  case x
  when Regexp then "re:" + x.source
  else Regexp === x ? "eq" : "no"
  end
end
p kind(/a/)
p kind("a")
p kind(nil)
p kind(2)
p(Regexp === /b/)
p(Regexp === 1)
p(/x/ =~ "x")
' 'is_a?(Regex)|when Regex'

expect_agree "try_convert_family" 'a = [1, 2]
p Array.try_convert(a).equal?(a)
p Array.try_convert("x")
h = { k: 1 }
p Hash.try_convert(h).equal?(h)
p String.try_convert("s"), String.try_convert(:s)
p Integer.try_convert(2.9), Integer.try_convert(-2.9), Integer.try_convert("7")
p Regexp.try_convert(/r/), Regexp.try_convert("r")
p IO.try_convert($stdout).equal?($stdout), IO.try_convert(1)
vals = [[1], { b: 2 }, "str", 7, 2.5, /re/, nil, :sym]
vals.each do |v|
  p [Array.try_convert(v), Hash.try_convert(v), String.try_convert(v),
     Integer.try_convert(v), Regexp.try_convert(v)]
end
p Array.try_convert([1]).size
' 'sp_try_conv_array|sp_try_conv_integer'

expect_agree "class_body_extend_constant_decl" 'module Greet
  def hi = "hi"
  def twice = hi + hi
end
module Outer
  module Deep
    def deep = "deep"
  end
end
class C
  extend Greet
end
class D
  extend Outer::Deep
end
module Mac
  def tag = :tag
end
class E
  extend Mac
  X = 1
end
p C.hi, C.twice, D.deep, E.tag, E::X
' 'extend Greet|extend Outer::Deep'

# A module_function method is both a module method and a private instance
# method, so a class that EXTENDS and INCLUDES the module gets it twice: as the
# class method `extend` transplanted and as the instance method `include` made.
# A class method that hands an already-nilable parameter to it must reach the
# module's def with `T?`, because Ruby's own body nil-TESTS the value (the
# guard raises) -- an assertion at the call would raise where Ruby answers.
expect_agree "module_function_nilable_param_through_mixin" 'module Coordinates
  module_function
  def coordinate(value)
    raise ArgumentError, "bad" if value.nil?
    value
  end
end
class Foo
  extend Coordinates
  include Coordinates
  def self.parse(arg) = coordinate(arg)
  def inst(arg) = coordinate(arg)
end
p Foo.parse(3)
p Foo.new.inst(4)
p Coordinates.coordinate(5)
begin
  Foo.parse(nil)
rescue ArgumentError => e
  puts e.message
end
' 'coordinate(value : Int64?)'

expect_agree "struct_data_reopen_method_inherited" 'class Struct
  def as_json
    to_h
  end
end
Point = Struct.new(:x, :y)
p Point.new(1, 2).as_json
p Point.new(1, 2).to_h

class Data
  def summary
    "#{label}:#{to_h.size}"
  end

  def label
    "data"
  end
end
Coord = Data.define(:lat, :lng)
p Coord.new(lat: 1, lng: 2).summary
' 'def as_json|def summary'

# Ruby's Enumerable quantifiers are the desugared `__enum_all?`/`__enum_any?`/
# `__enum_one?` helper calls; Crystal's own quantifiers answer the same for an
# Array or a Range receiver in all three forms (block, pattern argument and
# no-block truthiness), so the passthrough allowlist claims them.
expect_agree "enum_quantifier_passthrough" 'p [1, 2, 3].all? { |x| x > 0 }
p [1, 2, 3].any? { |x| x > 2 }
p [1, 2, 3].any? { |x| x > 3 }
p [1, 2, 3].one? { |x| x == 2 }
p [1, 1].one? { |x| x == 1 }
p (1..5).all?
p (1..5).any?
p (1..5).one?
p (1..5).none?
p (1..5).all?(Integer)
p (1..5).any?(String)
p (1..1).one?
p [nil, false].any?
p [nil, 1].all?
' 'any?|all?|one?'

# Kernel#__dir__ is the source file's directory, a fact of the table: the
# parser stamps a required file's own directory on the node, so the emitter
# answers it as a compile-time string literal (the same rule the C backend
# gives). $LOAD_PATH is the runtime's own Array, which exists from the start
# even though every `require` is resolved at compile time, so MUTATING it works
# where an unset global slot was nil; handing the Array to the program (a read
# of its entries) keeps a named refusal, because those entries are the
# installation's own.
expect_agree "kernel_dir_is_a_source_literal" 'p __dir__.is_a?(String)
p __dir__.length > 0
$LOAD_PATH.unshift "/nowhere/lib"
$LOAD_PATH.push "/nowhere/test"
$LOAD_PATH << "/nowhere/more"
p :ok
' '@@LOAD_PATH : Array(String)? = [] of String|SpGlob.g_LOAD_PATH.not_nil!.unshift'

expect_refuse 'default entries' 'p $LOAD_PATH.size
'

# ENV's enumeration/query surface rides a String-Hash SNAPSHOT: the analyzer
# retargets ENV.keys/each/select/count{}/fetch{}/to_h/assoc at a receiverless
# `__env_to_h` call, exactly as the C backend emits sp_env_to_h(). Crystal's
# `ENV.to_h` IS that value -- a Hash(String, String) copied at call time, so a
# later ENV write is not seen by the snapshot (Ruby's rule too) -- and the Hash
# machinery then serves every name the desugar produces.
expect_agree "env_enumeration_is_a_snapshot" 'ENV["ZZ_SNAP"] = "1"
h = ENV.to_h
ENV["ZZ_SNAP"] = "2"
p h["ZZ_SNAP"]
p ENV.to_h["ZZ_SNAP"]
ENV.delete("ZZ_SNAP")
p ENV.to_h.key?("ZZ_SNAP")
p ENV.keys.count { |k| k == "ZZ_SNAP" }
p ENV.fetch("ZZ_MISS") { |k| "missing:#{k}" }
' 'ENV.to_h'

# `Hash.new(d)` written in an ARGUMENT position or as an optional parameter's
# default is renamed `__hash_new_default` (the analyzer cannot pick a variant
# there). The default rides through sp_hash_dflt, so a missing key AND
# `default` answer it, and the destination names the kind when it can (the
# optional parameter's own stores) or takes the boxed carrier when it cannot.
expect_agree "hash_new_default_off_a_first_binding" 'def bump(n, memo = Hash.new(0))
  memo[n] += 1
  memo
end
p bump(:a)
p bump(:a)
def tag(t, memo = Hash.new(""))
  memo[t] += "y"
  memo
end
p tag(:k)
p Hash.new(0)
p [] << Hash.new(7)
' 'sp_hash_dflt(Hash(Symbol, Int64).new, 0_i64)|Hash(SpValue, SpValue).new'

# A local whose ONLY write is a bare `Hash.new` is emitted as the boxed carrier
# `Hash(SpValue, SpValue)` (a real Crystal Hash), so its size/length read is a
# NATIVE call, not the boxed sp_send_any seam (which takes only an SpValue and
# has no container arm). Ruby answers 0 before any key is inserted, `length` IS
# `size` on a Hash, and the boxed values render as Ruby's inspect.
expect_agree "bare_hash_new_local_reader" 'h = Hash.new
p h.size
p h.length
h[:a] = 1
p h.size
p h
' 'Hash(SpValue, SpValue).new|.size()'

# Crystal's integer operators do NOT promote: the result takes the RECEIVER's
# width and the argument is converted with an overflow check, so an Int32
# reader (size/length/bytesize/count) beside a big Int64 value raises
# Arithmetic overflow where Ruby answers the exact Integer. The arithmetic
# operand emission widens the Int32 receiver to Int64.
expect_agree "integer_width_receiver_promotes" 'big = -9223372036854775807 - 1
h = { "a" => 1 }
p h.fetch("z") { |k| k.size + big }
s = "hello"
n = s.size
p n + big
p s.size + big
' '.to_i64'

# Ruby's `**` and Integer#pow with a literal NEGATIVE exponent answer an
# Integer for a base of 1 or -1, the Rational 1/base**|e| for every other
# non-zero base, and ZeroDivisionError for a zero base. Crystal's Int#**
# compiles and then raises ArgumentError at run time for every negative
# exponent, so the emitter decides each statically known base.
expect_agree "integer_pow_negative_literal" 'p 1 ** -3, (-1) ** -3, (-1) ** -4
p (2 ** -1).class
p 2 ** -2
begin
  0 ** -1
rescue ZeroDivisionError => e
  puts e.message
end
p 1.pow(-1), (-2).pow(-3)
a = [3, 0]
p a[0].pow(-2)
begin
  a[1] ** -1
rescue ZeroDivisionError => e
  p e.message
end
' 'sp_rat_make'

# A Data.define constructor is `(*args, **kwargs)`: a short positional list, a
# missing member, an unknown keyword and a positional beside a keyword are all
# statically decidable ArgumentErrors, and Crystal's synthesized constructor
# would reject each at compile time. The emitted raise carries Ruby's text.
expect_agree "data_ctor_static_argument_error" 'P = Data.define(:x, :y)
def show
  yield
rescue ArgumentError => e
  puts e.message
end
show { P.new(1) }
show { P.new }
show { P.new(x: 1) }
show { P.new(x: 1, y: 2, z: 3) }
show { P.new(x: 1, z: 2) }
show { P.new(1, y: 2) }
show { P.new(1, 2, 3) }
p P.new(x: 1, y: 2)
p P.new(1, 2)
'

# File::SEPARATOR and File::PATH_SEPARATOR are Strings (Crystal's SEPARATOR is a
# Char and it has no PATH_SEPARATOR), and Process.spawn's out:/err: redirect a
# stream to a path the child opens itself, answering the pid at once.
expect_agree "file_separator_and_spawn_redirect" 'p [File::NULL, File::SEPARATOR, File::PATH_SEPARATOR]
h = { out: File::NULL }
p h[:out]
pid = Process.spawn("echo", "SHOULD-NOT-APPEAR", out: File::NULL, err: File::NULL)
sleep 0.3
p pid > 0
puts "redirected"
'

# Ruby passes a trailing bare keyword hash as ONE MORE POSITIONAL argument when
# the callee declares no keyword parameters (`f(a: 1)` is `f({a: 1})`), and a
# receiverless `new(<keywords>)` inside a Data class's own class method is the
# Data constructor's keyword form (its synthesized initialize is `*, @m : T`).
expect_agree "keyword_hash_as_positional_argument" 'def opts_of(o)
  o
end
p opts_of(a: 1, b: 2)
p opts_of({a: 1})
class Store
  def initialize
    @h = {}
  end
  def update(other)
    other.each { |k, v| @h[k] = v }
    self
  end
  attr_reader :h
end
s = Store.new
s.update(z: nil)
p s.h
module M
  P = Data.define(:name)
  class P
    def self.of(name) = new(name: name)
  end
end
p M::P.of("x").name
'

expect_agree "string_new_capacity_and_encoding_hints" 'p String.new("x", capacity: 100)
p String.new(capacity: 50)
p String.new("a", encoding: "UTF-8")
p String.new("b", capacity: 4, encoding: "utf-8")
s = String.new("ab", capacity: 8)
s << "c"
p s
def seed_of(v) = String.new(v, capacity: 32)
p seed_of("hello")
'

# The explicit `self.new(<keywords>)` in a Data class method is the same
# constructor as the receiverless `new(...)` (Ruby's `self` there is the class),
# and a Struct member whose only value is nil is the boxed slot.
expect_agree "data_self_new_keyword_ctor_and_nil_member" 'Size = Data.define(:w, :h)
Box = Data.define(:name, :size) do
  def self.default = new(name: "box", size: Size.new(w: 3, h: 4))
  def self.explicit = self.new(name: "self", size: Size.new(w: 5, h: 6))
end
p Box.default.size.w
p Box.explicit.size.w
p Box.explicit
Pair = Struct.new(:left, :right)
[Pair.new(1, nil)].each { |q| p q.left, q.right }
'
expect_agree "data_kwsplat_static_source" 'P = Data.define(:x, :y)
h = { x: 1, y: 2 }
p P.new(**h)
p P.new(**{ x: 3, y: 4 })
'

# Ruby's Array#bsearch / #bsearch_index block protocol, pinned at landing
# (n308): EVERY answer is classified on its own -- a Number's sign picks the half
# (a NEGATIVE answer searches the LOWER half), zero is the hit, true records the
# element and searches lower, false and nil search higher -- over a receiver
# emitted as a concrete Crystal Array, in find-any and find-minimum form.
expect_agree_file "array_bsearch_find_any" "test/array_bsearch_find_any.rb"
expect_agree_file "bsearch_find_any_mixed" "test/bsearch_find_any_mixed.rb"

if [ "$COLLECT" = 1 ]; then
  parallel_run
fi

if [ "$ok" = 1 ]; then
  echo "crystal-difference-test: PASS (agree=$n_agree refuse=$n_refuse diverge=$n_diverge)"
else
  echo "crystal-difference-test: FAIL (agree=$n_agree refuse=$n_refuse diverge=$n_diverge)"
  exit 1
fi
