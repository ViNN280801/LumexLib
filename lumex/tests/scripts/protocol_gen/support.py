# Helpers of the tests of lumex_protocol_gen.py (Python 3.8, standard library).
import importlib.util
import json
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))
SCRIPT = os.path.join(ROOT, "Scripts", "ProtocolTools", "lumex_protocol_gen.py")
DATA = os.path.join(HERE, "data")
EXAMPLES = os.path.join(ROOT, "lumex", "examples", "protocol")


def load_generator():
    spec = importlib.util.spec_from_file_location("lumex_protocol_gen", SCRIPT)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


gen = load_generator()

# An invented greenhouse vent controller: every construct the checks look at
# stands on a line of its own, so that a test can name the line it breaks.
BASE = """{
  "lumex_protocol": 1,
  "namespace": "vent",
  "enums": [
    { "name": "mode", "type": "u8", "reflected": true,
      "values": { "closed": 0, "open": 1, "stuck": 2 } },
    { "name": "mode_code", "type": "int",
      "values": { "closed": 0, "open": 1, "stuck": 2 } }
  ],
  "layouts": [
    { "name": "state_t", "fields": [
        { "name": "mode", "type": "u8", "enum": "mode" },
        { "name": "angle", "type": "u16_be", "scale": "1/10", "unit": "percent" },
        { "name": "cycles", "type": "u32_be" } ] },
    { "name": "refusal_t", "fields": [ { "name": "code", "type": "u8" } ] }
  ],
  "dialogue": { "state_from": { "row": "STATE", "field": "mode" }, "state_enum": "mode_code" },
  "rows": [
    { "id": "STATE", "key": "0x01", "description": "Read the state", "reply": "state_t",
      "options": { "idempotent": true, "retries": 2 } },
    { "id": "OPEN", "key": "0x02", "description": "Open the vent",
      "request": [ { "name": "angle", "type": "u8" } ],
      "reply": { "ack_nak": [ "u8", "refusal_t" ] },
      "options": { "accepted_in": [ "closed" ], "timeout": 500 } },
    { "id": "SHUT", "key": "0x03", "description": "Shut the vent" }
  ],
  "layers": [
    { "name": "vent_v1",
      "header": { "key": { "at": [ 0, 1 ] }, "key_width": 1 },
      "wire": { "length_prefix": { "width": 1 } } }
  ]
}
"""


def base():
    return json.loads(BASE)


def write(text, name="vent.protocol.json", directory=None):
    directory = directory or tempfile.mkdtemp(prefix="lumex_gen_")
    path = os.path.join(directory, name)
    with open(path, "w", encoding="utf-8", newline="") as stream:
        stream.write(text)
    return path


def generate(text, name="vent.protocol.json"):
    """(header text or None, error lines) of a description text."""
    return gen.generate(write(text, name), None)


def errors(text, name="vent.protocol.json"):
    header, lines = generate(text, name)
    return lines


def position(text, needle, nth=0, shift=0):
    """(line, column) of the nth occurrence of needle in text, shift
    characters further."""
    at = -1
    for _ in range(nth + 1):
        at = text.index(needle, at + 1)
    at += shift
    before = text[:at]
    return before.count("\n") + 1, at - (before.rfind("\n") + 1) + 1


def expect_error(test, text, needle, path, message, nth=0,
                 name="vent.protocol.json", shift=0):
    """The description has exactly the error at needle: its line and column,
    path and message."""
    line, col = position(text, needle, nth, shift)
    want = "%s:%d:%d: error: %s%s" % (name, line, col,
                                      path + ": " if path else "", message)
    test.assertEqual(errors(text, name), [want])


def replaced(old, new, count=1):
    """BASE with old replaced by new (old must be there)."""
    assert old in BASE, old
    return BASE.replace(old, new, count)


def first_error(text, name="vent.protocol.json"):
    """The first error line (a mistake may bring a follow-up error)."""
    lines = errors(text, name)
    assert lines, "no error"
    return lines[0]


def expect_first(test, text, needle, path, message, nth=0,
                 name="vent.protocol.json", shift=0):
    line, col = position(text, needle, nth, shift)
    test.assertEqual(first_error(text, name), "%s:%d:%d: error: %s%s" % (
        name, line, col, path + ": " if path else "", message))


def line_of(needle, nth=0, text=None):
    return position(text if text is not None else BASE, needle, nth)[0]


def run_cli(*args, env=None):
    process = subprocess.run([sys.executable, SCRIPT] + list(args),
                             stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                             universal_newlines=True, env=env)
    return process.returncode, process.stdout, process.stderr
