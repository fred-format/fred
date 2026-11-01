import fred
from reform.load import load_field


def clean_field(data):
    return {k: v for k, v in data.items() if v and v != 0}


def field(name, data, meta=None):
    return load_field(name, data, meta or {})


class TestFieldLoader:
    def test_load_field_examples(self):
        assert field("User", {}) == {
            "type": "string",
            "name": "user",
            "label": "User",
            "validators": [],
            "filters": [],
            "description": None,
            "id": None,
            "default": None,
            "widget": None,
        }