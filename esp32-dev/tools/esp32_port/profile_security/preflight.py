"""Host reference for untrusted JSON intake; NOT an executable profile validator."""
import json
from decimal import Decimal, InvalidOperation

# Initial resource budgets, subject to target heap and community corpus tests.
MAX_BYTES = 16 * 1024
MAX_DEPTH = 12
MAX_NODES = 2048
MAX_STRING_BYTES = 1024
MAX_KEY_BYTES = 64
MAX_NUMBER_CHARS = 64
MAX_CONTAINER_ITEMS = 128

class Rejected(ValueError):
    pass

def _depth_guard(text):
    depth = 0
    quoted = escaped = False
    for c in text:
        if quoted:
            if escaped:
                escaped = False
            elif c == '\\':
                escaped = True
            elif c == '"':
                quoted = False
        elif c == '"':
            quoted = True
        elif c in '[{':
            depth += 1
            if depth > MAX_DEPTH:
                raise Rejected('nesting limit')
        elif c in ']}':
            depth -= 1
            if depth < 0:
                raise Rejected('unbalanced JSON')

def _pairs(pairs):
    result = {}
    if len(pairs) > MAX_CONTAINER_ITEMS:
        raise Rejected('object member limit')
    for k, v in pairs:
        if k in result:
            raise Rejected('duplicate key')
        result[k] = v
    return result

def _number(token):
    if len(token) > MAX_NUMBER_CHARS:
        raise Rejected('numeric token too long')
    if any(c in token for c in '.eE'):
        # Preserve numeric meaning before semantic validation. Float rounding
        # could turn a small nonzero value into a disabled zero sentinel.
        try:
            value = Decimal(token)
        except InvalidOperation as e:
            raise Rejected('invalid decimal') from e
        if (not value.is_finite() or abs(value.as_tuple().exponent) > 64
                or value.copy_abs() > 2**53-1):
            raise Rejected('decimal outside intake budget')
        return value
    value = int(token)
    if not -(2**53-1) <= value <= 2**53-1:
        raise Rejected('integer outside interoperable range')
    return value

def _constant(_):
    raise Rejected('non-JSON numeric constant')

def _string(value, limit):
    try:
        encoded = value.encode('utf-8', errors='strict')
    except UnicodeError as e:
        raise Rejected('invalid Unicode scalar') from e
    if len(encoded) > limit or '\x00' in value:
        raise Rejected('invalid string length or NUL')

def parse_untrusted_json(data: bytes) -> dict:
    """Return only parsed data. No storage, execution, schema approval or I/O."""
    if not isinstance(data, bytes) or not 0 < len(data) <= MAX_BYTES:
        raise Rejected('request size/type')
    try:
        text = data.decode('utf-8', errors='strict')
        _depth_guard(text)
        result = json.loads(text, object_pairs_hook=_pairs, parse_int=_number,
                            parse_float=_number, parse_constant=_constant)
    except (UnicodeError, json.JSONDecodeError, RecursionError) as e:
        raise Rejected('invalid JSON encoding or syntax') from e
    if not isinstance(result, dict):
        raise Rejected('root must be object')
    stack = [result]
    nodes = 0
    while stack:
        value = stack.pop()
        nodes += 1
        if nodes > MAX_NODES:
            raise Rejected('node limit')
        if isinstance(value, dict):
            for k, v in value.items():
                _string(k, MAX_KEY_BYTES)
                stack.append(v)
        elif isinstance(value, list):
            if len(value) > MAX_CONTAINER_ITEMS:
                raise Rejected('array item limit')
            stack.extend(value)
        elif isinstance(value, str):
            _string(value, MAX_STRING_BYTES)
    return result
