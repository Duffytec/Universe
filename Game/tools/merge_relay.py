"""Pool selected F7 exports offline, with equal weight per export.

python merge_relay.py -o team.relay one.json two.json
python merge_relay.py --method gradient -o step.relay a.json b.json

The gradient mode requires identical starting parameters. The default averages
the resulting policies, even if trained from different parameters. A .relay
file only contains four numbers and a format tag. Drop it onto the Q console.
"""
import argparse
import json
import math
from pathlib import Path


POLICY = "harbour-relay-v1"
FEATURES = ["progress", "blocked", "continue", "reverse"]


def clamp(value):
    return min(4.0, max(-4.0, value))


def read_update(path):
    with path.open("rb") as stream:
        data = stream.read(8193)
    if len(data) > 8192:
        raise ValueError("oversized update")
    row = json.loads(data)
    if (type(row) is not dict or row.get("policy") != POLICY
            or row.get("features") != FEATURES or row.get("algorithm") != "REINFORCE"
            or row.get("gamma") != 0.89 or row.get("step_size") != 0.38):
        raise ValueError("incompatible policy")
    episodes, count = row.get("episodes"), row.get("deliveries")
    if (type(episodes) is not int or type(count) is not int
            or not 1 <= episodes <= 999999999 or not 0 <= count <= episodes):
        raise ValueError("invalid episode totals")
    for key, limit in (("before", 4), ("gradient", 20), ("after", 4)):
        v = row.get(key)
        if (type(v) is not list or len(v) != 4
                or any(type(x) not in (int, float) or not -limit <= x <= limit for x in v)):
            raise ValueError(f"invalid {key}")
    for a, g, b in zip(row["before"], row["gradient"], row["after"]):
        if abs(clamp(a + 0.38 * g) - b) > 1e-10:
            raise ValueError("update does not reproduce exported weights")
    return row


def pool(rows, method):
    def mean(key, i):
        return math.fsum(row[key][i] for row in rows) / len(rows)

    if method == "gradient":
        w = rows[0]["before"]
        if any(row["before"] != w for row in rows):
            raise ValueError("different base policies, cannot average gradients")
        return [clamp(w[i] + 0.38 * mean("gradient", i)) for i in range(4)]
    return [clamp(mean("after", i)) for i in range(4)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("exports", nargs="+", type=Path)
    parser.add_argument("-o", "--output", required=True, type=Path)
    parser.add_argument("--method", default="model", choices=("model", "gradient"))
    args = parser.parse_args()
    if args.output.suffix != ".relay":
        parser.error("output must use the .relay extension")
    try:
        if len({file.resolve() for file in args.exports}) != len(args.exports):
            raise ValueError("duplicate input path")
        result = pool([read_update(p) for p in args.exports], args.method)
        with args.output.open("x", encoding="ascii", newline="\n") as file:
            file.write(POLICY + " " + " ".join(format(x, ".17g") for x in result) + "\n")
    except (OSError, ValueError, RecursionError) as exc:
        parser.error(str(exc))
    print(len(args.exports), "updates,", args.method, "->", args.output)


if __name__ == "__main__":
    main()
