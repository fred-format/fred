from .form import Form, Field

import fred


def parse(data: object) -> Form:
    """
    Parse a FRED data structure and return the corresponding Form object..
    """

    spec = {}
    fields = [parse_field(k, v, spec) for k, v in data["fields"].items()]
    return Form(
        fields=tuple(fields)
    )


def parse_field(key, obj, spec=None) -> Field:
    kwargs = {}
    name = key.lower()
    label = key
    kind = 'string'
    return Field(kind, name, label, **kwargs)
