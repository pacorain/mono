#!/usr/bin/env bash
# Uploads a mailbox's Sieve scripts over JMAP and activates main.sieve.
# Usage: upload-sieve.sh DIR [PRIVATE_DIR]. DIR is named after the address;
# PRIVATE_DIR holds the mailbox's scripts from the private mailrules repo,
# which never show in the logs (the Actions logs are public).
# Needs STALWART_URL and SIEVE_PASSWORD. Scripts removed from DIR stay on
# the server; delete them in the web admin.
set -euo pipefail

dir=${1%/}
private=${2:-}
private=${private%/}
user=$(basename "$dir")
base=${STALWART_URL%/}
[ -f "$dir/main.sieve" ] || { echo "::error::$dir has no main.sieve"; exit 1; }

files=("$dir"/*.sieve)
private_names='[]'
if [ -n "$private" ] && [ -d "$private" ]; then
  shopt -s nullglob
  for file in "$private"/*.sieve; do
    name=$(basename "$file" .sieve)
    # No names here: a file name can say who a rule is about.
    if [ -e "$dir/$name.sieve" ]; then
      echo "::error::A private script for $user has the same name as a public one; rename it in mailrules."
      exit 1
    fi
    files+=("$file")
    private_names=$(jq -c --arg n "$name" '. + [$n]' <<< "$private_names")
  done
  shopt -u nullglob
fi

# The password goes in a curl config file, not on the command line.
auth=$(mktemp)
trap 'rm -f "$auth"' EXIT
printf 'header = "Authorization: Basic %s"\n' \
  "$(printf '%s:%s' "$user" "$SIEVE_PASSWORD" | base64 -w0)" > "$auth"

session=$(curl -fsS -K "$auth" "$base/.well-known/jmap")
account=$(jq -r '.primaryAccounts["urn:ietf:params:jmap:sieve"] // empty' <<< "$session")
[ -n "$account" ] || { echo "::error::$user has no JMAP Sieve account"; exit 1; }
# The session's URLs name the public host; keep only their paths.
api="$base$(jq -r .apiUrl <<< "$session" | sed -E 's#^https?://[^/]+##')"
upload="$base$(jq -r .uploadUrl <<< "$session" | sed -E 's#^https?://[^/]+##')"
upload=${upload//\{accountId\}/$account}

jmap() {
  jq -c --arg a "$account" \
    '{using: ["urn:ietf:params:jmap:core", "urn:ietf:params:jmap:sieve"],
      methodCalls: [[.method, (.args + {accountId: $a}), "0"]]}' \
    | curl -fsS -K "$auth" -H 'Content-Type: application/json' --data-binary @- "$api" \
    | jq -e '.methodResponses[0] | if .[0] == "error" then error(tostring) else .[1] end'
}

# Script name -> id, for the scripts already on the server.
existing=$(jq -n '{method: "SieveScript/get", args: {ids: null, properties: ["name"]}}' \
  | jmap | jq -c '.list | map({(.name): .id}) | add // {}')

create='{}' update='{}'
for file in "${files[@]}"; do
  name=$(basename "$file" .sieve)
  blob=$(curl -fsS -K "$auth" -H 'Content-Type: application/sieve' \
    --data-binary @"$file" "$upload" | jq -er .blobId)
  id=$(jq -r --arg n "$name" '.[$n] // empty' <<< "$existing")
  if [ -n "$id" ]; then
    update=$(jq -c --arg id "$id" --arg b "$blob" '. + {($id): {blobId: $b}}' <<< "$update")
  else
    create=$(jq -c --arg n "$name" --arg b "$blob" '. + {($n): {name: $n, blobId: $b}}' <<< "$create")
  fi
done

main=$(jq -r '.main // "#main"' <<< "$existing")
result=$(jq -n --argjson c "$create" --argjson u "$update" --arg m "$main" \
  '{method: "SieveScript/set", args: {create: $c, update: $u, onSuccessActivateScript: $m}}' | jmap)
# Stalwart checks each script when it's saved; show why one was refused.
# For a private script, only the kind of error (its reason can quote it).
refused=$(jq -c --argjson p "$private_names" --argjson e "$existing" '
  ($e | to_entries | map({(.value): .key}) | add // {}) as $names
  | (.notCreated // {}) + (.notUpdated // {}) | to_entries
  | map(($names[.key] // .key) as $n
        | if ($p | index($n)) then {private: .value.type} else {($n): .value} end)' <<< "$result")
if [ "$refused" != "[]" ]; then
  echo "::error::Stalwart refused a Sieve script for $user"
  jq . <<< "$refused"
  exit 1
fi
echo "Uploaded $(jq -n --argjson c "$create" --argjson u "$update" '($c + $u) | length') script(s) for $user ($(jq length <<< "$private_names") private); main is active."
