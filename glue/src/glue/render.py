import collections
import datetime
from functools import singledispatch

import sidekick as sk
from .types import URI, SymbolBase, Tagged, c_escape_string


@singledispatch
def render_to_source(src):
    raise TypeError('unsupported type: %s' % src.__class__.__name__)


# Quick and dirty raw string renderers
render_to_source.register(int, str)
render_to_source.register(float, str)
render_to_source.register(bool, str)
render_to_source.register(SymbolBase, str)
render_to_source.register(URI, str)


@render_to_source.register(str)
def _(x):
    return '"%s"' % c_escape_string(x)


@render_to_source.register(bytes)
def _(x):
    return '#`%s`' % (repr(x)[2:-1].replace('`', '\\`'))


@render_to_source.register(datetime.datetime)
def _(x):
    if 1000 <= x.year < 9999:
        return x.strftime('%FT%T%z')
    else:
        return iso_year(x.year) + x.strftime('%m-%dT%T%z')


def iso_year(year):
    """
    Return a valid ISO representation (YYYY, +/-YYYYYY, etc) for the given
    year.

    Notice that strftime() does not return valid ISO years.
    """
    if 0 <= year < 1000:
        return '%04d' % year
    elif -9999 <= year < 0:
        return '%05d' % year
    elif 10000 <= year < 999999:
        return '%06d' % year
    elif -999999 <= year < -9999:
        return '%07d' % year
    elif 1000 <= year < 9999:
        return str(year)
    else:
        msg = 'year is not in the valid [-999999, 999999] ISO range: %r' % year
        raise ValueError(msg)


@render_to_source.register(datetime.time)
def _(x):
    return x.strftime('%T%z')


@render_to_source.register(datetime.date)
def _(x):
    if 1000 <= x.year < 9999:
        return x.strftime('%F')
    else:
        return iso_year(x.year) + x.strftime('%m-%d')


@render_to_source.register(Tagged)
def _(x):
    return '%s %s' % (x.tag, render_to_source(x.data))


@render_to_source.register(list)
@render_to_source.register(collections.Sequence)
def _(x):
    data = ', '.join(map(render_to_source, x))
    return '[%s]' % data


@render_to_source.register(tuple)
def _(x):
    data = ', '.join(map(render_to_source, x))
    return '(%s)' % data


@render_to_source.register(dict)
@render_to_source.register(collections.Mapping)
def _(x):
    f = render_to_source
    data = ', '.join('%s: %s' % (f(k), f(v)) for k, v in x.items())
    return '{%s}' % data


@render_to_source.register(sk.record)
def _(x):
    f = render_to_source
    items = x.items().__dict__
    data = ', '.join('%s = %s' % (f(k), f(v)) for k, v in items)
    return '{ %s }' % data


@render_to_source.register(sk.Record)
def _(x):
    f = render_to_source
    items = x.items().__dict__
    data = ', '.join('%s = %s' % (f(k), f(v)) for k, v in items)
    return '{ %s }' % data


@render_to_source.register(sk.Record)
def _(x):
    f = render_to_source
    data = ', '.join('%s = %s' % (f(k), f(v)) for k, v in x._items())
    return '{ %s }' % data
