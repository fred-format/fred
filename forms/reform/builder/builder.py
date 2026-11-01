from sidekick import import_later

from ..parser import parse
from ..form import Form, Field


ALIASES = {
    "django": import_later('.django:DjangoBuilder', package=__package__),
    "flask": import_later('.flask:FlaskWTFBuilder', package=__package__),
    "wtforms": import_later('.wtforms:WTFormsBuilder', package=__package__),
}

def build(form: Form, builder=None):
    """
    Build form from FRED representation.
    
    Args:
        fred:
            A FRED data structure representing the given form.
        builder:
            A Builder instance or a string describing 
    """

    if builder is None:
        builder = ALIASES['wtforms'](form)
    elif isinstance(builder, str):
        cls = ALIASES[builder]
        builder = cls(form)
    
    return builder.build_class()


class Builder:
    """
    Interpreter
    """

    def __init__(self, form: Form):
        self.form = form

    def _abstract(self, *args, **kwargs):
        raise NotImplementedError('please implement in base_class')

    def _abstract_field(self, *args, **kwargs):
        return self.generic_field_handler(*args, **kwargs)

    # Abstract methods
    base_class = _abstract
    
    field_string = _abstract_field
    field_text = _abstract_field
    field_password = _abstract_field
    
    field_date = _abstract_field
    field_datetime = _abstract_field
    field_time = _abstract_field
    
    field_boolean = _abstract_field
    field_integer = _abstract_field
    field_float = _abstract_field
    
    # Concrete implementations
    def build_class(self):
        base = self.base_class()
        ns = self.namespace()
        name = self.form.config.name
        bases = base if isinstance(base, tuple) else (base,)
        return type(name, bases, ns)

    def namespace(self):
        ns = {}
        for field_contrib in self.fields():
            ns.update(field_contrib)
        return ns

    def fields(self):
        f = self.form
        return [self.field(f) for f in self.form.fields]

    def field(self, field):
        attr = field.kind
        handler = getattr(self, 'field_' + attr, self.generic_field_handler)
        args, kwargs = self.prepare_field(field)
        return handler(*args, **kwargs)

    def prepare_field(self, field):
        return (field,), {}

    def generic_field_handler(self, field):
        raise NotImplementedError