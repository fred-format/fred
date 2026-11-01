import ox
from ox.helpers import singleton, second, identity, constant, from_map, first
from sidekick import record

from .lexer import lexer, TOKENS
from .types import Tagged, QualifiedSymbol, Symbol

keyword_map = {'True': True, 'False': False, 'Null': None}


#
# Conversion of atomic types
#
def to_int(x):
    return int(x.replace('_', ''))


def to_int_binary(x):
    return int(x.replace('0b', '').replace('_', ''), 2)


def to_int_octal(x):
    return int(x.replace('0o', '').replace('_', ''), 8)


def to_int_hexadecimal(x):
    return int(x.replace('0x', '').lower().replace('_', ''), 16)


def to_float(x):
    return float(x.replace('_', ''))


def to_str(x):
    return x[1:-1]


def to_tagged_str(x, y):
    return Tagged(to_symbol(x), y)


def to_qtagged_str(x, y):
    return Tagged(to_qualified_symbol(x), y)


def to_record(data):
    return record(**dict(data))


to_symbol = Symbol
to_qualified_symbol = QualifiedSymbol


def not_implemented(*args):
    return NotImplemented


to_uri = to_date = to_time = to_datetime = to_bytes = not_implemented

#
# Creates glue parser
#
parser_rules = [
    # Document is the start symbol for the parser
    ('document : sub_document', singleton),
    ('document : sub_document NEWLINE', lambda x, _: [x]),
    ('document : sub_document newlines document', lambda x, _, y: [x] + y),
    ('sub_document : expr', identity),
    ('sub_document : newlines sub_document', second),
    ('newlines : NEWLINE', constant(None)),
    ('newlines : NEWLINE newlines', constant(None)),

    # Expressions
    ('expr : atom', identity),
    ('expr : tagged', identity),
    ('expr : tuple', identity),
    ('expr : list', identity),
    ('expr : map', identity),
    ('expr : record', identity),

    # Tagged
    ('tagged : SYMBOL expr', to_tagged_str),
    ('tagged : QUALIFIED_SYMBOL expr', to_qtagged_str),

    # Tuple
    ('tuple : open_tuple sequence RPAREN', lambda _a, data, _b: tuple(data)),
    ('tuple : open_tuple RPAREN', lambda *args: ()),
    ('open_tuple : LPAREN', constant(None)),
    ('open_tuple : open_tuple NEWLINE', constant(None)),

    # List
    ('list : open_list sequence RBRACKET', second),
    ('list : open_list RBRACKET', lambda *args: []),
    ('open_list : LBRACKET', constant(None)),
    ('open_list : open_list NEWLINE', constant(None)),

    # List/tuple contents
    ('sequence : expr', lambda x: [x]),
    ('sequence : expr separator', lambda x, _: [x]),
    ('sequence : expr separator sequence', lambda x, _, y: [x] + y),

    # Map
    ('map : open_map pairs RBRACE', lambda _a, data, _b: dict(data)),
    ('map : open_map RBRACE', lambda x, y: {}),
    ('open_map : LBRACE', constant(None)),
    ('open_map : open_map NEWLINE', constant(None)),

    # Map contents
    ('pairs : pair', singleton),
    ('pairs : pair separator', lambda x, _: [x]),
    ('pairs : pair separator pairs', lambda x, _, y: [x] + y),
    ('pair  : expr COLON expr', lambda key, _, value: (key, value)),

    # Record
    ('record : open_map assignments RBRACE',
     lambda _a, data, _b: to_record(data)),
    ('assignments : assignment', singleton),
    ('assignments : assignment separator', lambda x, _: [x]),
    ('assignments : assignment separator assignments', lambda x, _, y: [x] + y),
    ('assignment  : SYMBOL EQUAL expr', lambda lhs, _, rhs: (lhs, rhs)),

    # Separator of collection items
    ('separator : COMMA', constant(None)),
    ('separator : NEWLINE', constant(None)),
    ('separator : separator NEWLINE', constant(None)),

    # Atoms
    ('atom : INTEGER', to_int),
    ('atom : BINARY', to_int_binary),
    ('atom : OCTAL', to_int_octal),
    ('atom : HEXADECIMAL', to_int_hexadecimal),
    ('atom : FLOAT', to_float),
    ('atom : SYMBOL', to_symbol),
    ('atom : STRING', to_str),
    ('atom : BYTES', to_bytes),
    ('atom : DATE', to_date),
    ('atom : TIME', to_date),
    ('atom : DATETIME', to_datetime),
    ('atom : URI', to_uri),
    ('atom : KEYWORD', from_map(keyword_map)),
]

parser = ox.make_parser(parser_rules, tokens=TOKENS, debug=True)


def parse(source):
    """
    Parse a string of Glue source.
    """
    tokens = lexer(source)
    return parser(tokens)
