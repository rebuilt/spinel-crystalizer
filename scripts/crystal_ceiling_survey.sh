#!/usr/bin/env bash
# Compound-ceiling survey for the Crystal backend ladder.
#
# crystal_obstacle_survey.sh answers "what does fixing ONE bucket buy" (the
# sole obstacle). The ladder makes multi-bucket decisions -- a rung usually
# carries several names, or two related reasons at once -- and the right
# question is: for a SET of fixes, how many refused programs have ALL of their
# obstacles inside the set? Those are the programs that stop being refused when
# every fix in the set lands. That count is a CEILING, not a prediction: the
# programs land on PASS, DIFF, or BUILDFAIL according to whatever the refusal
# was masking (rung #1 measured 140 clear -> 31 PASS).
#
# Every "spinel-crystal-why: " reason is mapped to a key (see key() below).
# The two per-name families keep the method name (subset:<name>,
# recv_obj:<name>) so a name-list rung's ceiling is exact; everything else
# collapses to one family key (exception classes to exc_class, class-name
# collisions to cls_name, ...). The SETS table in the awk below models the
# candidate rungs -- edit it to ask a new question.
#
# Output: per set, the ceiling and the top keys that still block, i.e. what
# the next rung behind this one would have to add.
#
# Usage: crystal_ceiling_survey.sh [list-file]   (default: crystal_corpus_list.sh)
#        JOBS=8 crystal_ceiling_survey.sh
set -u
cd "$(git rev-parse --show-toplevel)" || exit 1
LIST="${1:-}"
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

if [ -n "$LIST" ]; then
  programs=$(grep -v '^[[:space:]]*$' "$LIST" | sort -u)
else
  programs=$(scripts/crystal_corpus_list.sh)
fi
N=$(printf '%s\n' "$programs" | grep -c .)

# One log per program (a shared stderr temp file races under xargs -P). The
# program gets stdin from /dev/null so a stdin-reading test cannot eat the list.
export SPINEL_CRYSTAL_WHYS=1
printf '%s\n' "$programs" | xargs -P "${JOBS:-16}" -I{} bash -c \
  'n=$(echo "$1" | tr "/" "_" | sed "s/\.rb$//")
   bin/spinel --target crystal "$1" -S >/dev/null 2>"$0/$n.log" </dev/null || true' \
  "$TMP" {}

cat > "$TMP/agg.awk" <<'AWK'
# Map one "spinel-crystal-why: " reason to a ceiling key. The two per-name
# families are matched before their generic fallbacks; a few fixable-looking
# constants and shapes get their own key so a set can name them.
function key(r,    q) {
  if (match(r, /^method '[^']*' is not in the Crystal subset/)) {
    q = substr(r, 9); return "subset:" substr(q, 1, index(q, "'") - 1) }
  if (match(r, /^method '[^']*' is not available on this receiver \(Crystal's Object has no such method\)/)) {
    q = substr(r, 9); return "recv_obj:" substr(q, 1, index(q, "'") - 1) }
  if (r ~ /^method '[^']*' is not available on this receiver \(Crystal's String is immutable/) return "shovel"
  if (r ~ /Crystal's GC has no start/) return "gc_start"
  if (r ~ /Crystal's GC has no stat/) return "gc_stat"
  if (r ~ /^method '[^']*' is not available on this receiver \(Ruby's class-object reflection/) return "cls_reflect"
  if (r ~ /^method '[^']*' is not available on this receiver/) {
    r = substr(r, index(r, "(") + 1); sub(/\)?$/, "", r); return "recv_other:" r }
  if (r ~ /^the exception class/) return "exc_class"
  if (r ~ /instance variable with a poly/) return "ivar_poly"
  if (r ~ /^a side-effecting statement in a class\/module body/) return "body_stmt"
  if (r ~ /^a lambda\/proc/) return "lambda"
  if (r ~ /^pattern matching/) return "case_in"
  if (r ~ /^an integer that overflows/) return "bigint"
  if (r ~ /^a keyword-argument hash in a positional/) return "kw_hash"
  if (r ~ /^a class named/) return "cls_name"
  if (r ~ /^a yielding method in a program/) return "yield_poly"
  if (r ~ /^keyword\/rest parameters/) return "kwrest"
  if (r ~ /^the constant '[^']*' \(Crystal spells the class Regex/) return "const_regexp"
  if (r ~ /^Hash\.new\(default\) in value position/) return "hash_default"
  if (r ~ /global variable/) return "globals"
  gsub(/'[^']*'/, "'X'", r); return r
}
# ---- SETS table -------------------------------------------------------------
# A key is a member of a set when: it is one of the names_cheap / recv_obj_ok
# names under its per-name family, or its literal key text appears in the
# set's list. SETS[s] is one space-padded string; keys containing spaces
# (recv_other:..., unclassified tails) match as substrings, so keep those
# entries exact.
BEGIN {
  split("S1_names_gc S2_names_gc_recv S3_plus_shovel_rename S4_plus_exc S5_plus_structural S6_plus_chokepoints", setname, " ")
  nsets = 6
  # Rung #2 candidate: the second cheap not-in-subset batch (probe list, see
  # docs/internals/crystal-backend.md "E10 rung #2") + GC elision. FAM[s]
  # lists which per-name families the set admits; without it every set would
  # take every family's names through the family fast-path in in_set().
  names_cheap = " to_sym zero? between? sort! uniq! sort_by! collect collect! reverse_each each_char lines ord oct object_id printf pp to_h replace product === "
  # + the Object-receiver names (probe: equal?/eql?/respond_to?/frozen?/then/freeze).
  recv_obj_ok = " equal? eql? respond_to? frozen? then freeze "
  FAM["S1_names_gc"] = " names_cheap "
  SETS["S1_names_gc"] = " gc_start gc_stat "
  FAM["S2_names_gc_recv"] = " names_cheap recv_obj_ok "
  SETS["S2_names_gc_recv"] = SETS["S1_names_gc"]
  # + String#<< rebinding, the Regexp constant spelling, Hash.new(default).
  SETS["S3_plus_shovel_rename"] = SETS["S2_names_gc_recv"] " shovel const_regexp hash_default "
  FAM["S3_plus_shovel_rename"] = FAM["S2_names_gc_recv"]
  # + the exception-class family -- measured no-go (cr-e2-exception-shim),
  #   kept as the reference line for what that rung WOULD have cleared.
  SETS["S4_plus_exc"] = SETS["S3_plus_shovel_rename"] " exc_class "
  # + the two big structural buckets -- reference ceiling for structural work.
  SETS["S5_plus_structural"] = SETS["S4_plus_exc"] " ivar_poly lambda "
  FAM["S4_plus_exc"] = FAM["S3_plus_shovel_rename"]
  FAM["S5_plus_structural"] = FAM["S3_plus_shovel_rename"]
  # + the four medium structural chokepoints (class-body execution order,
  #   keyword/rest parameters, keyword-hash-to-positional, generic globals)
  #   and the class-name rename -- where the ladder runs out of air.
  SETS["S6_plus_chokepoints"] = SETS["S5_plus_structural"] " body_stmt kwrest kw_hash globals cls_name "
  FAM["S6_plus_chokepoints"] = FAM["S5_plus_structural"]
}
function in_names_cheap(k) { sub(/^subset:/, "", k); return index(" " names_cheap, " " k " ") > 0 }
function in_recv_obj(k)    { sub(/^recv_obj:/, "", k); return index(" " recv_obj_ok, " " k " ") > 0 }
function in_set(s, k) {
  if (k ~ /^subset:/)  return index(FAM[s], " names_cheap ") > 0 && in_names_cheap(k)
  if (k ~ /^recv_obj:/) return index(FAM[s], " recv_obj_ok ") > 0 && in_recv_obj(k)
  return index(SETS[s], " " k " ") > 0 || (k ~ / / && index(SETS[s], k) > 0)
}
# ---- per-program records ----------------------------------------------------
# Facts stream out as: "clear <set> <prog>" / "block <set> <key>" / "refused <prog>".
FNR == 1 { flush(); delete seen; delete keys; ns = 0; prog = FILENAME; sub(/.*\//, "", prog); sub(/\.log$/, "", prog) }
/^spinel-crystal-why: / {
  s = $0; sub(/^spinel-crystal-why: /, "", s)
  k = key(s)
  if (!(k in seen)) { seen[k] = 1; keys[++ns] = k }
}
END { flush() }
function flush(   i, j, s, blocked) {
  if (ns == 0) return
  print "refused " prog
  for (j = 1; j <= nsets; j++) {
    s = setname[j]; blocked = 0
    for (i = 1; i <= ns; i++)
      if (!in_set(s, keys[i])) { print "block " s " " keys[i]; blocked = 1 }
    if (!blocked) print "clear " s " " prog
  }
}
AWK

awk -f "$TMP/agg.awk" "$TMP"/*.log > "$TMP/facts"

echo "programs: $N   refused: $(grep -c '^refused ' "$TMP/facts")"
echo
for s in S1_names_gc S2_names_gc_recv S3_plus_shovel_rename S4_plus_exc S5_plus_structural S6_plus_chokepoints; do
  printf "ceiling %-24s %5d\n" "$s" "$(grep -c "^clear $s " "$TMP/facts")"
  grep "^block $s " "$TMP/facts" | cut -d' ' -f3- | sort | uniq -c | sort -rn | head -6 | sed 's/^/    blocked-by /'
done
