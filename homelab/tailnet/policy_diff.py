"""Compare the live tailnet policy with the repo's, from a saved Terraform plan.

Usage: policy_diff.py PLAN_JSON OUT_MD
Writes a Markdown report and prints removals=N for $GITHUB_OUTPUT.
"""

import difflib
import json
import sys


def hujson_to_json(text):
    """Strip // and /* */ comments and trailing commas, leaving strings alone."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == '"':
            j = i + 1
            while j < n and text[j] != '"':
                j += 2 if text[j] == "\\" else 1
            out.append(text[i : j + 1])
            i = j + 1
        elif text.startswith("//", i):
            i = text.find("\n", i)
            i = n if i < 0 else i
        elif text.startswith("/*", i):
            end = text.find("*/", i + 2)
            i = n if end < 0 else end + 2
        else:
            out.append(c)
            i += 1
    stripped = "".join(out)
    # Drop commas that only whitespace separates from a closing bracket.
    result, k = [], 0
    while k < len(stripped):
        ch = stripped[k]
        if ch == ",":
            m = k + 1
            while m < len(stripped) and stripped[m] in " \t\r\n":
                m += 1
            if m < len(stripped) and stripped[m] in "]}":
                k += 1
                continue
        if ch == '"':
            m = k + 1
            while m < len(stripped) and stripped[m] != '"':
                m += 2 if stripped[m] == "\\" else 1
            result.append(stripped[k : m + 1])
            k = m + 1
            continue
        result.append(ch)
        k += 1
    return json.loads("".join(result))


def canon(value):
    return json.dumps(value, sort_keys=True, separators=(",", ":"))


def removals(live, repo, path=""):
    """Everything in live that the repo drops or changes. List items match whole."""
    found = []
    if isinstance(live, dict) and isinstance(repo, dict):
        for key, value in live.items():
            sub = f"{path}.{key}" if path else key
            if key not in repo:
                found.append((sub, value))
            else:
                found += removals(value, repo[key], sub)
    elif isinstance(live, list) and isinstance(repo, list):
        kept = {canon(item) for item in repo}
        for idx, item in enumerate(live):
            if canon(item) not in kept:
                found.append((f"{path}[{idx}]", item))
    elif canon(live) != canon(repo):
        found.append((path, live))
    return found


def lines_of(policy):
    """One line per rule or key, so the diff reads rule by rule."""
    out = []
    for key in sorted(policy):
        value = policy[key]
        if isinstance(value, list):
            out += [f"{key}:"] + [f"  {json.dumps(item, sort_keys=True)}" for item in value]
        elif isinstance(value, dict):
            out += [f"{key}:"] + [f"  {k}: {json.dumps(value[k], sort_keys=True)}" for k in sorted(value)]
        else:
            out.append(f"{key}: {json.dumps(value)}")
    return out


def policy_change(plan):
    for rc in plan.get("resource_changes", []):
        if rc["type"] == "tailscale_acl":
            before = (rc["change"].get("before") or {}).get("acl")
            after = (rc["change"].get("after") or {}).get("acl")
            return before, after
    raise SystemExit("no tailscale_acl in the plan")


def main(plan_path, out_path):
    with open(plan_path) as f:
        before, after = policy_change(json.load(f))
    live = hujson_to_json(before) if before else {}
    repo = hujson_to_json(after)

    diff = list(difflib.unified_diff(lines_of(live), lines_of(repo), "live", "repo", lineterm=""))
    gone = removals(live, repo)

    lines = ["### Tailnet policy: live vs this PR", ""]
    if not diff:
        lines.append("No difference from the live policy (comments and formatting ignored).")
    else:
        lines += ["```diff", *diff, "```"]
    if gone:
        lines += ["", f"**{len(gone)} removed or changed** (a changed rule counts as removed):", ""]
        lines += [f"- `{p}`: `{canon(v)}`" for p, v in gone]
    with open(out_path, "w") as f:
        f.write("\n".join(lines) + "\n")
    print(f"removals={len(gone)}")


if __name__ == "__main__":
    main(*sys.argv[1:3])
