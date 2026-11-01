from sidekick import Record


class Config(Record):
    name: str = 'Form'
    method: str = 'GET'


class Form(Record):
    """
    Represent a form
    """
    fields: tuple = ()
    config: Config = Config()

    def json(self):
        """Convert form to JSON"""
        return dict(self.M)


class Field(Record):
    """
    Represent a field in a form.
    """
    kind: str
    name: str
    label: str
    validators: tuple = ()
    filters: tuple = ()
    optional: bool = False
    description: str = None
    id: str = None
    default: object = None
    widget: object = None

    def json(self):
        """Convert form Field to JSON"""
        return dict(self.M)

    def to_dict(self):
        return dict(self.M)

