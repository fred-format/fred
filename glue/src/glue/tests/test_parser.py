import glue.parser
import glue.rdparser
from glue.types import Tagged, Symbol
from sidekick import record


class TestExamples:
    parse = staticmethod(glue.parser.parse)

    def test_tagged_is_right_associative(self):
        res = self.parse('Foo Bar 42')[0]
        assert res.tag == Symbol('Foo')
        assert res.data.tag == Symbol('Bar')
        assert res.data.data == 42


class TestGoodExamples:
    parse = staticmethod(glue.parser.parse)

    def test_good_examples(self, good_documents):
        for data, doc, lineno in good_documents:
            try:
                ast = self.parse(data)
            except:
                print('file %r, lineno %s' % (doc, lineno))
                print(data)
                raise
            assert len(ast) != 0

    def test_tuples(self, good_documents):
        for file, doc, lineno in good_documents:
            if doc != 'containers_tuple':
                continue

            try:
                ast = self.parse(file)[0]
            except:
                print('file %r, lineno %s' % (doc, lineno))
                print(file)
                raise
            assert ast == (1, "two") or ast == ()

    def test_lists(self, good_documents):
        for file, doc, lineno in good_documents:
            if doc != 'containers_list':
                continue

            try:
                ast = self.parse(file)[0]
            except:
                print('file %r, lineno %s' % (doc, lineno))
                print(file)
                raise
            assert ast == [1, 2] or ast == []

    def test_maps(self, good_documents):
        for file, doc, lineno in good_documents:
            if doc != 'containers_map':
                continue

            try:
                ast = self.parse(file)[0]
            except:
                print('file %r, lineno %s' % (doc, lineno))
                print(file)
                raise
            assert ast == {'one': 1, 'two': 2} or ast == {}

    def test_records(self, good_documents):
        for file, doc, lineno in good_documents:
            if doc != 'containers_record':
                continue

            try:
                ast = self.parse(file)[0]
            except:
                print('file %r, lineno %s' % (doc, lineno))
                print(file)
                raise
            assert ast == record(one=1, two="two")

    def test_tags(self, good_documents):
        for file, doc, lineno in good_documents:
            if doc != 'containers_tag':
                continue

            try:
                ast = self.parse(file)[0]
            except:
                print('file %r, lineno %s' % (doc, lineno))
                print(file)
                raise
            assert isinstance(ast, Tagged)


class TestExamplesRecursive(TestExamples):
    parse = staticmethod(glue.rdparser.parse)


class TestGoodExamplesRecursive(TestGoodExamples):
    parse = staticmethod(glue.rdparser.parse)
