import io
import re
import ox
from ox import helpers as f


CONSTANTS = {
    'true': True, 'false': False, 'null': None,
    '+inf': float('inf'), '-inf': float('-inf'), 'nan': float('nan'),
}
RE_SYMBOL = re.compile(r'[$\w\.-]+')


lexer = ox.make_lexer([
    ('STRING', r'"[^"\\]*(\\["\\\/bfnrtu][^"\\]*)*"'),
    ('INTEGER', r'\-?([1-9][0-9]*|0)'),
    ('DECIMAL', r'\.[0-9]+'),
    ('EXPONENT', r'[eE][+-]?[0-9]+'),
    ('SYMBOL', r'[$\w\.-]+'),
    ('CONSTANT', r'true|false|null|\+inf|\-inf|nan'),
    ('CONTROL', r'[{}(),[\]:=]'),
])


parser = ox.make_parser([
    ('expr : number | string | tagged | array | object', f.identity),
    ('expr : CONSTANT', CONSTANTS.get),

    # Numbers
    ('number : INTEGER', int),
    ('number : INTEGER DECIMAL', lambda x, y: float(x + y)),
    ('number : INTEGER EXPONENT', lambda x, y: float(x + y)),
    ('number : INTEGER DECIMAL EXPONENT', lambda x, y, z: float(x + y + z)),

    # Strings
    ('string : STRING', f.clean_string >> f.unescape_string),
    ('symbol : string | SYMBOL', f.identity),

    # Tagged values
    ('tagged : SYMBOL meta expr', lambda x, y, z: Tagged(x, y, z)),
    ('tagged : SYMBOL expr', lambda x, y: Tagged(x, {}, y)),
    ("tagged : '(' SYMBOL meta_body ')'", lambda x, y: Tagged(x, y, None)),

    # Arrays
    ("array : '[' items ']'", f.identity),
    ("items : item*", f.identity),
    ("item  : expr | expr ','", f.identity),

    # Objects
    ("object      : '{' object_body '}'", f.identity),
    ("object_body : object_elem*", dict),
    ("object_elem : object_item | object_item ','", f.identity),
    ("object_item : symbol ':' expr", f.args),
    ("object_item : symbol", lambda x: (x, True)),

    # Meta
    ("meta      : '(' meta_body ')'", f.identity),
    ("meta_body : meta_elem*", dict),
    ("meta_elem : meta_item | object_item ','", f.identity),
    ("meta_item : symbol '=' expr", f.args),
    ("meta_item : symbol", lambda x: (x, True)),
])


def is_symbol(st):
    "Return True if string is a valid symbol"

    if st and RE_SYMBOL.fullmatch(st):
        return st[0] not in '0123456789.-'
    return False


def loads(src):
    """
    Read Glue data
    """
    return parser(lexer(src))


def dumps(obj):
    """
    Serialize a compatible Python object as a Glue data string.
    """
    file = io.StringIO()
    dump(obj, file)
    return file.getvalue()


def dump(obj, file):
    """
    Dumps a Glue serialization of object into file.
    """
    write = file.write
    
    if isinstance(obj, (int, float)):
        write(str(obj))

    elif obj is None:
        write('null')

    elif isinstance(obj, str):
        write('"')
        write(obj)
        write('"')
    
    elif isinstance(obj, Tagged):
        if obj.value is None:
            write('(' + obj.tag)
            if obj.meta:
                dump_dict(obj.meta, file, ' ', ') ', '=')
            else:
                write(')')
        else:
            write(obj.tag + ' ')
            if obj.meta:
                dump_dict(obj.meta, file, '(', ') ', '=')
            dump(obj.value, file)

    elif isinstance(obj, list):
        if obj:
            items = iter(obj)
            write('[')
            dump(next(items), file)
            for item in items:
                write(', ')
                dump(item, file)
            write(']')
        else:
            write('[]')

    elif isinstance(obj, dict):
        dump_dict(obj, file)
        
    else:
        type_name = obj.__class__.__name__
        raise TypeError('cannot serialize %s instances' % type_name)


def dump_pair(pair, file, sep):
    k, v = pair
    write = file.write
    
    if is_symbol(k):
        write(k)
        if v is not True:
            write(sep)
            dump(v, file)
    else:
        dump(k, file)
        write(sep + ' ')
        dump(v, file)


def dump_dict(obj, file, open='{', close='}', sep=': '):
    write = file.write
    if obj:
        items = iter(obj.items())
        write(open)
        dump_pair(next(items), file, sep)
        for item in items:
            write(', ')
            dump_pair(item, file, sep)
        write(close)
    else:
        write(open + close)


class Tagged:
    """
    A tagged object.
    """
    def __init__(self, tag: str, meta: dict, value: object):
        self.tag = tag
        self.meta = meta
        self.value = value

    def __iter__(self):
        yield self.tag
        yield self.meta
        yield self.value

    def __repr__(self):
        return 'Tag(%r, %r, %r)' % (self.tag, self.meta, self.value) 





from pprint import pprint

srcs = [
    'Date "2020-10-12"',
    '[0, 1, 10, 1.0, 1e-20, true, false, null, +inf, -inf]',
    '{"foo": "bar", ham: "spam", "eggs"}',
    '{ham spam eggs}',
    '(nil)',
    '(nil foo=42)',
] 

for src in srcs:
    print(src)
    # print('\nTokens:')
    # pprint(lexer(src))
    obj = loads(src)
    print('\nParsed:')
    pprint(obj)
    print('\nDumps:')
    print(dumps(obj))
    print('\n\n')
