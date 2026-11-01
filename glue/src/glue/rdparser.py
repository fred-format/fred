from collections import deque, namedtuple

from glue.types import Symbol
from ox.helpers import from_map
from sidekick import record
from .lexer import lexer
from .parser import to_int, to_float, to_symbol, to_str, to_bytes, \
    to_date, to_time, to_datetime, to_uri, keyword_map, to_qtagged_str, \
    to_tagged_str


class Parser:
    """
    Recursive descent parser implementation.
    """

    atomic_types = {
        'INTEGER', 'BINARY', 'OCTAL', 'HEXADECIMAL', 'FLOAT', 'SYMBOL',
        'STRING', 'BYTES', 'DATE', 'TIME', 'DATETIME', 'URI', 'KEYWORD',
    }
    atomic_converters = {
        'INTEGER': to_int, 'BINARY': to_int, 'OCTAL': to_int,
        'HEXADECIMAL': to_int, 'FLOAT': to_float,
        'SYMBOL': to_symbol, 'STRING': to_str, 'BYTES': to_bytes,
        'DATE': to_date, 'TIME': to_time, 'DATETIME': to_datetime,
        'URI': to_uri, 'KEYWORD': from_map(keyword_map),
    }

    def __init__(self, tokens, debug=True):
        self.tokens = deque(tokens)
        self.debug = debug

        if debug:
            for attr in dir(self):
                if attr.startswith('parse'):
                    func = _debug_wrap(getattr(self, attr))
                    setattr(self, attr, func)

    def peek(self):
        return self.tokens[0]

    def is_next_type(self, type):
        try:
            return self.tokens[0].type == type
        except IndexError:
            return False

    def pop(self):
        tk = self.tokens.popleft() if self.tokens else None
        if self.debug:
            print('pop:', tk)
        return tk

    def pop_exact(self, type):
        tok = self.pop()
        if tok.type != type:
            raise self.unexpected_token_error()
        return tok

    def next_of(self, types):
        tk = self.pop()
        if tk.type not in types:
            raise self.unexpected_token_error()
        return tk

    def push(self, value):
        self.tokens.appendleft(value)

    def skip_whitespace(self):
        tokens = self.tokens
        while tokens and tokens[0].type == 'NEWLINE':
            tokens.popleft()

    def unexpected_token_error(self, tk=None):
        if tk is not None:
            self.push(tk)
        return SyntaxError('unexpected token: %r' % self.tokens[0])

    #
    # Recursive descent
    #
    def parse(self):
        if self.debug:
            print('Starting parsing:', self.tokens)
        try:
            result = self.parse_document()
        except Exception as ex:
            if self.debug:
                print()
                print('Error encountered during parsing:', ex)
                print('Tokens left:', list(self.tokens))
                print('\n')
            raise
        if self.debug:
            print('\n')
        return result

    def parse_document(self):
        ast = []
        while self.tokens:
            self.skip_whitespace()
            ast.append(self.parse_expr())
            self.skip_whitespace()
        return ast

    def parse_tagged(self):
        tk = self.next_of(('SYMBOL', 'QUALIFIED_SYMBOL'))
        symbol = to_symbol(tk.value)
        assert isinstance(symbol, Symbol), symbol

        if self.peek().type in {'EQUAL', 'COLON', 'COMMA', 'NEWLINE', 'RPAREN',
                                'RBRACKET', 'RBRACE'}:
            return symbol
        return to_tagged_str(symbol, self.parse_expr())

    def parse_expr(self):
        tok = self.peek().type
        if tok == 'SYMBOL' or tok == 'QUALIFIED_SYMBOL':
            return self.parse_tagged()
        elif tok == 'LPAREN':
            return self.parse_tuple()
        elif tok == 'LBRACKET':
            return self.parse_list()
        elif tok == 'LBRACE':
            return self.parse_map_or_record()
        elif tok in self.atomic_types:
            return self.parse_atom()
        else:
            raise self.unexpected_token_error()

    def _parse_sequence(self, open, close, parse_item):
        items = []
        self.pop_exact(open)
        self.skip_whitespace()
        while not self.is_next_type(close):
            items.append(parse_item())
            if not self.parse_separator_or_close_tag(close):
                break
        self.pop()
        return items

    def parse_separator_or_close_tag(self, type):
        tk = self.pop()
        if tk.type in ('COMMA', 'NEWLINE'):
            self.skip_whitespace()
            return not self.is_next_type(type)
        elif tk.type == type:
            return False
        else:
            raise self.unexpected_token_error(tk)

    def parse_tuple(self):
        items = self._parse_sequence('LPAREN', 'RPAREN', self.parse_expr)
        return tuple(items)

    def parse_list(self):
        return self._parse_sequence('LBRACKET', 'RBRACKET', self.parse_expr)

    def parse_map_or_record(self):
        items = self._parse_sequence('LBRACE', 'RBRACE',
                                     self.parse_map_or_record_item)
        if not items:
            return {}
        elif isinstance(items[0], MapItem):
            return {item.key: item.value for item in items}
        else:
            return record(**{str(item.lhs): item.rhs for item in items})

    def parse_map_or_record_item(self):
        first = self.parse_expr()
        sep = self.next_of(['COLON', 'EQUAL'])
        second = self.parse_expr()
        if sep.type == 'COLON':
            return MapItem(first, second)
        else:
            return RecordItem(first, second)

    def parse_atom(self):
        next = self.pop()
        try:
            func = self.atomic_converters[next.type]
        except KeyError:
            raise self.unexpected_token_error()
        return func(next.value)


MapItem = namedtuple('MapItem', ['key', 'value'])
RecordItem = namedtuple('RecordItem', ['lhs', 'rhs'])


def _debug_wrap(func):
    """
    Prints debugging messages before and after calling a parse_* function.
    """
    def wrapped(*args):
        data = repr(args) if args else ''
        rule_name = func.__name__[6:]
        print('reduce: %s %s' % (rule_name, data))
        result = func(*args)
        print('result of %s: %r' % (rule_name, result))
        return result

    return wrapped


def parse(source):
    """
    Parse input string of source code.
    """
    parser = Parser(lexer(source))
    return parser.parse()
