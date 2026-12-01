#!/usr/bin/env bash
# The Crystal backend's honesty gate: a construct it cannot translate must be
# REFUSED, naming the reason, rather than emitted as Crystal that fails to
# compile with a message about the wrong thing.
#
# A refusal is the contract. Emitting `Data` or `GC.start` and letting Crystal
# report "undefined constant Data" looks like a working translation until the
# build fails, and the diagnostic points at the compiler rather than at the
# missing feature. So each case below must (a) exit non-zero and (b) say WHY.
#
# Usage: crystal_reject_test.sh [path-to-spinel]
set -u
cd "$(git rev-parse --show-toplevel)" || exit 1
SPINEL="${1:-bin/spinel}"
tmp=$(mktemp -d /tmp/spinel-crystal-reject.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
ok=1

# expect_refuse <substring-of-diagnostic> <ruby source>
expect_refuse() {
  local want="$1" src="$2" out
  printf '%s\n' "$src" > "$tmp/case.rb"
  if out=$("$SPINEL" --target crystal "$tmp/case.rb" -S 2>&1); then
    echo "FAIL: compiled, but must be refused: $src"
    ok=0
    return
  fi
  case "$out" in
    *"$want"*) ;;
    *) echo "FAIL: refused without saying why (wanted: $want)"; echo "$out" | head -3; ok=0 ;;
  esac
}

# ---- constants with no Crystal counterpart -----------------------------------
expect_refuse "the constant 'Data'"          'p Data'
expect_refuse "the constant 'Socket'"        'p Socket'
expect_refuse "the constant 'Enumerator'"    'p Enumerator'
expect_refuse "the constant 'Queue'"         'q = Queue.new; p q'
expect_refuse "the constant 'RUBY_ENGINE'"   'p RUBY_ENGINE'
expect_refuse "the constant 'Float::NAN'"    'p Float::NAN'
expect_refuse "the constant 'Encoding'"      'p Encoding'
expect_refuse "the constant 'Module'"        'p Module'

# Shapes the target deliberately does not model. These used to reach Crystal
# and fail there with a message about the wrong thing; each must be a named
# refusal at its Ruby line.
expect_refuse "an instance variable in a class method" \
  'class C; def self.x = @x; end'
# A top-level ivar is main's slot and is emitted on the SpMain object -- except
# when its value is the shared-mutable String handle, which needs the lend
# model (a method that REASSIGNS the ivar must still append to the String it
# was handed), so that shape keeps its named refusal.
expect_refuse "a top-level instance variable" '@v = +"a"; @v << "b"'
expect_refuse "a return at the top level" 'return 1'
expect_refuse "ENV.delete with a block" 'ENV.delete("SPINEL_NOPE") { 1 }'
expect_refuse "Thread.new" 'Thread.new { 1 }'
expect_refuse "Fiber.new" 'Fiber.new { 1 }'
expect_refuse "Fiber storage access" 'Fiber[:k] = 1'
expect_refuse "a user-defined \`is_a?\`" \
  'class C; def is_a?(k) = true; end'

# The cheap-tail shapes whose Crystal surface has no exact equivalent.
expect_refuse "Array#fetch with a Bool index" 'p [1].fetch(true)'
expect_refuse "Range#last(n) on an endless" 'p((1..).last(2))'

# ---- exception classes with no Crystal counterpart ---------------------------
# A Ruby exception class Crystal does not define is refused by name in a
# rescue/raise. A shim mapped onto a broad class would silently miss (a
# `rescue TypeError` that never fires), which is the "compiles and disagrees"
# trap; a program's OWN exception class is emitted with a Crystal base (P24).
expect_refuse "the exception class 'TypeError' has no Crystal equivalent" 'begin; p 1; rescue TypeError; end'
expect_refuse "the constant 'TypeError' (Crystal has no TypeError exception class)" 'p TypeError'

# ---- methods that do not exist on this receiver ------------------------------
expect_refuse "method 'start' is not available on this receiver" 'x = GC.start; p x'
expect_refuse "method 'stat' is not available on this receiver"  'p GC.stat'
expect_refuse "method 'value' is not available on this receiver" 'Thread.new { 1 }.value'
expect_refuse "method 'locked?' is not available on this receiver" 'm = Mutex.new; p m.locked?'
# A String literal a mutator names becomes the shared mutable buffer (the corpus
# oracle runs CRuby without `--enable-frozen-string-literal`), but a container
# ELEMENT keeps the refusal: handing the live object out of a slot is the parked
# mutable-String value model.
expect_refuse "method '<<' is not available on this receiver" 's = "a"; [s][0] << "b"'
# ...while the same name on an Array is fine, so the rule is receiver-aware.
if ! "$SPINEL" --target crystal -e 'a = [1]; a << 2' -S >/dev/null 2>&1; then
  echo "FAIL: Array#<< was refused; the rule must be per-receiver, not per-name"
  ok=0
fi
# Time.at only translates for the one shape it matches.
# Time.at's sub-second forms translate now (Time.unix_ns); the keyword offset is
# the shape that still has no Crystal form.
expect_refuse "Time.at in a form this backend does not model" 'p Time.at(0, in: "+09:00")'

if [ "$ok" = 1 ]; then
  echo "crystal-reject-test: PASS"
else
  echo "crystal-reject-test: FAIL"
  exit 1
fi
