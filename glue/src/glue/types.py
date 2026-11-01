from abc import ABCMeta

import sidekick as sk
from .lexer import Tokens


class SymbolBase(metaclass=ABCMeta):
    """
    Common base class for Symbol and QualifiedSymbol
    """
    _regex = None
    __slots__ = '_string'

    def __init__(self, data):
        if data.__class__ is self.__class__:
            data = data._string
        elif not isinstance(data, str):
            raise TypeError('input data of invalid type: %r' % data)
        elif not self._regex.is_fullmatch(data):
            raise ValueError('not a valid symbol: %s' % data)
        self._string = data

    def __repr__(self):
        return '%s(%r)' % (self.__class__.__name__, self._string)

    def __str__(self):
        return self._string

    def __eq__(self, other):
        if other.__class__ is self.__class__:
            return self._string
        return NotImplemented

    def __hash__(self):
        return hash(self._string)


class Symbol(SymbolBase):
    """
    Represents a symbol (e.g.: foo_42)
    """
    _regex = Tokens.SYMBOL


class QualifiedSymbol(SymbolBase):
    """
    Represents a qualified Glue symbol (e.g.: $foo.bar.baz)
    """
    _regex = Tokens.QUALIFIED_SYMBOL


class URI:
    """
    Represents an URI.
    """
    __slots__ = 'string'

    def __init__(self, string):
        self._string = string

    def __repr__(self):
        return '%s(%r)' % (self.__class__.__name__, self._string)

    def __str__(self):
        data = c_escape_string(self._string)
        data = data.replace('>', '\\>')
        return '<%s>' % data


class Tagged(sk.Record):
    """
    A tagged Glue node.
    """
    tag = sk.field(SymbolBase)
    data = sk.field()

    def __init__(self, tag, data):
        if not isinstance(tag, SymbolBase):
            if '.' in tag:
                tag = QualifiedSymbol(tag)
            else:
                tag = Symbol(tag)
        self._init(tag, data)

    def __iter__(self):
        yield self.tag
        yield self.data

    def __repr__(self):
        clsname = self.__class__.__name__
        return '%s(%s, %r)' % (clsname, self.tag, self.data)

    def __str__(self):
        return '%s %s' % (self.tag, self.data)


def c_escape_string(str):
    """
    Convert all special caracters such as \n, \t, etc to their escaped forms
    (i.e., convert an \n to an actual backslash + n character)
    """
    return repr(str)[1:-1]
