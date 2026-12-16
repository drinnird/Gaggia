import json
import unittest
from decimal import Decimal
from preflight import parse_untrusted_json, Rejected, MAX_BYTES, MAX_DEPTH

class Tests(unittest.TestCase):
    def test_valid(self):
        obj = {'name':'Test espresso', 'phases':[{'target':{'start':0,'end':9}}]}
        self.assertEqual(parse_untrusted_json(json.dumps(obj).encode()), obj)
    def test_string_delimiters(self):
        obj = {'name':'[{}] " \\ ☕'}
        self.assertEqual(parse_untrusted_json(json.dumps(obj).encode()), obj)
    def test_reject(self):
        cases = {
            'empty': b'', 'oversized': b' '* (MAX_BYTES+1),
            'duplicate': b'{"a":1,"a":2}',
            'escaped_duplicate': b'{"a":1,"\\u0061":2}',
            'nested_duplicate': b'{"phase":{"x":1,"x":2}}',
            'nan': b'{"a":NaN}', 'infinity': b'{"a":Infinity}',
            'overflow': b'{"a":1e999}', 'big_integer': b'{"a":9007199254740992}',
            'long_number': b'{"a":'+b'1'*65+b'}',
            'invalid_utf8': b'{"a":"\xff"}', 'surrogate': b'{"a":"\\ud800"}',
            'nul': b'{"a":"\\u0000"}', 'trailing': b'{}{}', 'root_array': b'[]',
            'bad_syntax': b'{"a":}', 'deep': b'{"a":'+b'['*MAX_DEPTH+b'0'+b']'*MAX_DEPTH+b'}',
            'long_string': json.dumps({'a':'x'*1025}).encode(),
            'long_key': json.dumps({'x'*65:0}).encode(),
            'long_array': json.dumps({'a':[0]*129}).encode(),
            'too_many_members': json.dumps({str(i):0 for i in range(129)}).encode(),
            'too_many_nodes': json.dumps({'a':[[0]*128 for _ in range(17)]}).encode(),
        }
        for label, raw in cases.items():
            with self.subTest(label=label):
                with self.assertRaises(Rejected): parse_untrusted_json(raw)
    def test_exact_numeric_intake(self):
        for raw in (b'{"a":1e-9999}', b'{"a":0e999999}', b'{"a":9007199254740991.000000000001}', b'{"a":-9007199254740991.000000000001}'):
            with self.subTest(raw=raw), self.assertRaises(Rejected): parse_untrusted_json(raw)
        self.assertEqual(parse_untrusted_json(b'{"a":1e-64}')['a'], Decimal('1e-64'))
    def test_no_semantic_approval(self):
        # Syntax success must never be mistaken for permission to brew.
        self.assertEqual(parse_untrusted_json(b'{"waterTemperature":999}'), {'waterTemperature':999})

if __name__ == '__main__': unittest.main(verbosity=2)
