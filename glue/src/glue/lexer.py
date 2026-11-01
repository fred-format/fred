import collections

import ox
import ox.regex as tk
from ox.regex import safe


class TypeOrderedNamespace(type):
    def __prepare__(self, bases):
        ns = collections.OrderedDict()
        ns['_get_tokens'] = ns.__iter__
        return ns

SIGN = tk.Regex(r'-?')


class Tokens(metaclass=TypeOrderedNamespace):
    """
    A namespace that defines regex for basic Glue token.
    """

    # Singletons
    KEYWORD = tk.Regex(r'True|False|Null|Just')

    # Atoms
    SYMBOL = tk.SYMBOL
    QUALIFIED_SYMBOL = tk.QUALIFIED_SYMBOL
    URI = tk.Regex(r'<[^\n>]+>')
    BYTES = (
        tk.Regex(r'\$[a-zA-Z0-9]*') + tk.BQUOTE_STRING |
        tk.Regex(r'\$[a-fA-F0-9][a-fA-F0-9]+')
    )
    STRING = tk.DQUOTE_STRING
    FLOAT = SIGN + tk.FLOAT_UNDERSCORE
    DATE = tk.DATE
    TIME = tk.TIME
    DATETIME = tk.DATETIME
    INTEGER = SIGN + tk.INT_UNDERSCORE
    BINARY = SIGN + tk.BINARY_UNDERSCORE
    OCTAL = SIGN + tk.OCTAL_UNDERSCORE
    HEXADECIMAL = SIGN + tk.HEXADECIMAL_UNDERSCORE

    # Collections
    LPAREN = safe('(')
    RPAREN = safe(')')
    LBRACE = safe('{')
    RBRACE = safe('}')
    LBRACKET = safe('[')
    RBRACKET = safe(']')
    COLON = safe(':')
    COMMA = safe(',')
    EQUAL = safe('=')
    # Whitespace and comments
    NEWLINE = tk.Regex(r'\n')
    ignore_COMMENT = tk.PYTHON_COMMENT


lexer_rules = [(attr, getattr(Tokens, attr).pattern)
               for attr in Tokens._get_tokens()
               if not attr.startswith('_')]

import pprint
pprint.pprint(lexer_rules)

lexer = ox.make_lexer(lexer_rules, which='ply')
TOKENS = [x for x, y in lexer_rules if not x.startswith('ignore')]
