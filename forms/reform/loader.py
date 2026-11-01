from .parser import parse
from .builder import build
from functools import lru_cache
import fred


def load(data, *args, kind='wtforms', **kwargs):
    """
    Load a Fred template and return the corresponding JSON data structure.
    """

    form_class = load_class(data, kind)
    return form_class(*args, **kwargs)


def load_string(data, *args, kind='wtforms', **kwargs):
    """
    Load a Fred template and return the corresponding JSON data structure.
    """

    form_class = _load_class_from_string(data, kind)
    return form_class(*args, **kwargs)
    

@lru_cache(256)
def _load_class_from_string(data, kind):
    data = fred.loads(data)
    return load_class(data, kind)
    


def load_class(data, kind='wtforms'):
    """
    Load a FRED template and return the corresponding form class.
    """

    form = parse(data)
    return build(form, kind)

