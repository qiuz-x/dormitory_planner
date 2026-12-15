"""Check the warm start in each sparse model sent by a solver over JSON lines."""
import json
import subprocess
import sys


def violations(model):
    x = model["warm"]
    for index, (lo, hi, row) in enumerate(model["rows"]):
        value = sum(x[j] * coefficient for j, coefficient in row)
        if not lo - 1e-7 <= value <= hi + 1e-7:
            yield index, value, lo, hi


def audit(lines, reply=None):
    errors = 0
    for index, line in enumerate(lines):
        failed = list(violations(json.loads(line)))
        errors += len(failed)
        print("model", index, "invalid rows", len(failed), failed[:3], flush=True)
        if reply is not None:
            if index == 5:
                break
            print("[]", file=reply, flush=True)
    return int(errors > 0)


if __name__ == "__main__":
    if len(sys.argv) == 1:
        sys.exit(audit(sys.stdin))
    with subprocess.Popen(sys.argv[1:], stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE, text=True) as process:
        try:
            sys.exit(audit(process.stdout, process.stdin))
        finally:
            if process.poll() is None:
                process.terminate()
