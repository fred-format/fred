from .builder import Builder
from ..utils import map_keys, skip_keys
from wtforms import StringField
from wtforms import Form
from wtforms.validators import Optional


class WTFormsBuilder(Builder):
    FIELD_SKIP_KEYS = set()
    FIELD_KEYMAP = {'kind': 'cls'}
    FIELD_TYPES = {
        'string': StringField,
    }

    def base_class(self):
        return Form
 
    def prepare_field(self, field):
        kwargs = field.to_dict()
        kwargs = map_keys(self.FIELD_KEYMAP, kwargs)
        kwargs = skip_keys(self.FIELD_SKIP_KEYS, kwargs)
        kwargs['cls'] = self.FIELD_TYPES[kwargs['cls']]

        validators = []
        if kwargs.pop('optional', False):
            validators.append(Optional())
        kwargs['validators'] = tuple(validators)

        return (), kwargs

    def generic_field_handler(self, name, cls, **kwargs):
        return {name: cls(**kwargs)}
