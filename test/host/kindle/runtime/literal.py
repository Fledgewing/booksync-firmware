"""Strict decoder for the daemon's canonical literal encoder (test-only)."""
import re


def decode(data):
    if isinstance(data, bytes):
        data = data.decode("utf-8")
    at = 0

    def value(depth=0):
        nonlocal at
        assert depth <= 16
        if data[at] == '"':
            at += 1
            result = ""
            while data[at] != '"':
                c = data[at]
                at += 1
                if c == "\\":
                    if data[at].isdigit():
                        c = chr(int(data[at:at + 3]))
                        at += 3
                    else:
                        c = data[at]
                        assert c in '\\"'
                        at += 1
                result += c
            at += 1
            return result
        if data[at] == "{":
            at += 1
            result, array = {}, []
            while data[at] != "}":
                if data[at] == "[":
                    at += 1
                    key = value(depth + 1)
                    assert data[at:at + 2] == "]="
                    at += 2
                    assert key not in result
                    result[key] = value(depth + 1)
                else:
                    array.append(value(depth + 1))
                if data[at] != ",":
                    break
                at += 1
            assert data[at] == "}"
            at += 1
            assert not (array and result)
            return array if array else result
        for text, result in (("true", True), ("false", False), ("nil", None)):
            if data.startswith(text, at):
                at += len(text)
                return result
        match = re.match(r"-?(?:0|[1-9][0-9]*)(?:\.[0-9]+)?(?:[eE][+-]?[0-9]+)?", data[at:])
        assert match
        at += len(match[0])
        return float(match[0]) if any(c in match[0] for c in ".eE") else int(match[0])

    result = value()
    assert not data[at:].strip()
    return result
