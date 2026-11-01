from glue.lexer import lexer

from ox import Token


class TestLexer:
    def test_float(self):
        assert lexer('42.0') == [Token('FLOAT', '42.0')]

    def test_datetime(self):
        assert lexer('19:30') == [Token('TIME', '19:30')]

    def test_numbers(self):
        assert lexer('0xff') == [Token('HEXADECIMAL', '0xff')]
        assert lexer('-0x12') == [Token('HEXADECIMAL', '-0x12')]
        assert lexer('-0b10') == [Token('BINARY', '-0b10')]


    def test_simple_examples(self):
        toks1 = lexer('print "hello world!"')
        toks2 = lexer('print "hello world!" # comment')
        print(toks1)
        assert len(toks1) == len(toks2) == 2
        assert toks1 == toks2 == [
            Token('SYMBOL', 'print'),
            Token('STRING', '"hello world!"'),
        ]

    def test_good_examples(self, good_documents):
        for line, file, lineno in good_documents:
            try:
                tokens = lexer(line)
            except:
                print('file %r, line %s' % (file, lineno))
                print(line)
                raise
            assert len(tokens) != 0
