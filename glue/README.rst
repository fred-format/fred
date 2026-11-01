====================
Glue markup language
====================

Glue is a new markup language designed to be a type-safe JSON alternative.


Goals
=====

Glue is designed to provide a type safe alternative to JSON that does not require
(but allows) the use of an external schema. Similarly to JSON, Glue has two
main conflicting goals:

- Provide a text only serialization format for common data structures
- Simple to parse by machines and humans
- Be simple enough that it can be created by humans without sophisticated
  technical knowledge or tools

Differently from JSON:

- Being type safe by default and suitable to be deserialized into native data
  structures of statically typed languages.
- It must be able to represent simple tree structures in a type safe way.

Explicit non-goals:

- It is not a document serialization format.
- It is not a superset of another (more populare) format.

for communication between programs and, at the same time, have a lightweight s
yntax that makes it suitable for human


Concepts
========

Container types
---------------

Glue is structured using 4 different container types

List:
    An ordered aggregation of objects of the same type, e.g.: ``[1, 2, 3, 42]``

    Elements in a list should be separated by commas, newlines or both::

         [
            "separated by newline"
            "by", "commas",
            "trailing-comma is also allowed here",
        ]


Mapping:
    An association of objects of two different types, e.g.: ``{1: "one", 2: "two"}``.
    Mappings in Glue do not allow duplicated keys. Implementations should
    warn the user and ignore any following duplicates.

    Just like lists, items in a mapping might be separated by commas or newlines.
    Notice that the value must start at the same line of the corresponding key::

        {
            "John": "Beatles"
            "Mick": "Rolling Stones"
        }

Tuple:
    An aggregation of objects of different types, e.g.: ``(1, "one", 42)``. The
    type of a tuple is defined by the type of each component, so (1, 42) has a
    different type then (1, 2, 42) and ("one", 42).

    Glue has an empty tuple singleton represented as ``()``, but do not accept
    single-element tuples. Hence if you want something such as ``(42,)``
    just use a plain type as in ``42``.

Record:
    A tagged aggregation of objects of different types, e.g.:
    ``{ name = "John", age = 42 }``. Differently from tuples, record types recognize
    fields by name rather than by position. Hence ``{ age = 42, name = "John" }``
    has the same value/type of the previous object. Names can be any valid
    symbol (which is better defined in the Atoms/Symbol later).

    Record fields can span multiple lines and are separated either by commas or
    newlines::

        {
            name = "John"
            age = 42
        }

    Notice that there is no such type as the empty record ``{}`` since it has
    the same meaning as an empty tuple. In fact, ``{}`` is used to represent empty
    mappings.


Atoms
-----

Glue aims to represent common atomic types and extends JSON with a few
additional types commonly found in most programming languages.

Strings:
    A string is represented by a doubly-quoted stream of text: e.g.: ``"this is a string"``.
    Glue uses standard C escaping rules to escape unsafe characters such as
    ``\", \n, \t``, etc.

    Arbitrary ascii and unicode code points can also be inserted as the four
    letter sequence ``\x42`` or the six letter sequence ``\u0420``. Glue only
    accepts double quoted strings, unlike some other programming languages such
    as Python that treats both types of quoting as equivalent.

    Multi-line strings (WIP)::

        {
            code = """
                def fib(x):
                   return 1 if x <= 1 else x * fib(x - 1)
                """
        }

        Rules: both the opening """ and closing """ lines should contain
        only whitespace. The same amount of whitespace before the closing
        triple quote is removed from the string content.


Symbols:
    In Glue, a symbol is an acceptable value. Symbols are composed by lowercase
    and upper case letters, numbers, and underscore. Symbols cannot
    start with a number, e.g.: ``x, foo, foo_bar, FooBar, foo0, etc``.

Qualified symbols:
    Symbols can also be qualified with a full path in dot notation. Qualified
    symbols consists on sequences of symbols separated by a dot such as in
    ``foo.bar.baz``. Qualified symbols cannot be used as record names, but can
    be used as values anywhere that a value is expected.

    Internal qualified symbols start with a dollar sign (``$foo.bar.baz``) and
    can be used by specific implementations to define some kind of special
    behavior. Users are encouraged **never** using internal qualified symbols,
    but Glue parsers should accept them whenever a symbol might be expected.

Integers:
    Integers are represented as sequence of decimal digits with an optional
    sign, e.g.: ``42``. Glue accepts underscores to be placed between digits in
    order to help (or hinder) legibility. Those are all valid integers: ``-42,
    +1_000_000, -1_2_3, 0_0``). It is up to the user to avoid spurious
    representations.

Hexadecimal, octal, and binary:
    Integers can also be represented in hexadecimal, octal and binary bases.
    In each case, the rules are similar to integers, but they require a prefix,
    which is ``0x`` for hexadecimals, ``0o`` for octals and ``0b`` for binary.
    Those are all valid integers in non-decimal bases: ``0b10, 0o7, -0xff,
    +0xAB_42``.

Floats:
    Floats can be represented as a decimal integer followed by fractional part
    such as in ``42.0``. It is valid to omit trailing zeros or leading zeros as in
    ``42., .42`` (obviously ``.`` is not a valid float literal and should be
    represented either as ``0.0, 0., .0, 00.0``, etc.

    Glue also accepts scientific notation using the lowercase exponent format:
    ``4.2e+1``. The sign of the exponent is required, for both positive and
    negative exponents. The exponent can be any valid integer representation.

    The following constants are also valid floating point literals: ``+Inf``,
    ``-Inf`` , ``NaN``. The signal is required for both Inf constants.

Booleans:
    There are exactly two boolean constants: ``True`` and ``False``.

Null value:
    Values are not nullable by default, hence ``[1, 2, Null]`` is an invalid
    list. Nullable types can be either ``Null`` or ``Just <value>``, hence the
    previous list should be written as ``[Just 1, Just 2, Null]``.

Dates, Times and Datetimes:
    Glue represents date in an ISO compatible format. It does not support full
    compatibility with the format, since that would be unnecessarily complicated
    and could conflict with other Glue syntax. Glue dates are valid ISO dates,
    but not all ISO dates are valid Glue dates

    **Date:** 2017-10-2
    **Time:** 12:30, 12:30Z, 12:30+3:00
    **Datetime:** 2017-10-2T12:30+3:00

    Dates, times and datetimes are separate types and cannot be mixed on
    lists and other uniform data structures.

URIs:
    Uris are represented as ``<https://github.com/fabiommendes/glue.git>``.
    Implementations *may* validate the actual URI against the RFC specification,
    but should always allow users to define arbitrary domains that are not
    sanctioned by the RFC (such as in ``<mydomain:hello world>``).

    A Glue document is considered to be *well formed*, but *invalid* if it
    contains an ill-formed URI such as ``<https:google>``. Implementations should
    allow the user to load invalid, but well formed documents.

    If a ``>`` symbol is present inside the URI contents, it should be escaped
    using ``\>``. The backslash is always used to escape the next character
    and it understands all escape sequences as it is operated inside strings.

Binary data:
    Binary data can be encoded in several different ways inside a text file.
    Glue accepts basic hexadecimal encoding with the syntax: ``$AA2f32``.
    Hexadecimal encoding accepts any mix of lowecase and uppercase letters from
    A to F and digits. An hex encoded binary stream encodes each byte with two
    characters and hence must have an even number of elements after the ``$``
    sign (e.g.: ``$010`` is an invalid binary literal).

    Binary data can also be ascii encoded or use arbitrary encodings by
    using backtick string notation::

        ascii  : $`hello`
        base64 : $b64`2f23kf3f=`
        z85    : $z85`2(df-f23kf3f=`
        custom : $custom`32342s-=`

    Where custom is a valid symbol name. If the content of a binary blob
    contains a back tick, it could be escaped as ``\```. The other escape
    sequences such as (\n, \t, etc) may or may not be accepted depending on the
    specific encoding.

    It is possible to use triple back ticks to encode large streams of data::

        $```
        Hello world
        How are you?
        ```

    Similarly to strings, the opening and closing triple backticks lines cannot
    contain data and it automatically removes indentation at the same level
    as the closing triple back ticks.

    The meaning of a newline in a triple back ticks binary string is encoding
    dependent. Some encodings might simply ignore them (e.g., base64 and z85),
    while others might interpret it as some specific byte (e.g., ascii).


Tags
----

Objects can be tagged by arbitrary (qualified or non-qualified) symbols. This
creates a new independent type. Tags are applied simply by putting a symbol
before an arbitrary Glue value::

    Point (42, 1)

This tags the tuple "(42, 1)" with the symbol "Point". Tags can be nested and
are applied from right to left::

    Verified Point (42, 1)

This could be read as ``(Verified (Point (42, 1)))``, altough Glue does not
accept the parenthesis syntax.

Tags are useful to assign arbitrary user types. Glue parsers may automatically
convert data to specific types in the host language using the information
provided by the tags. Glue does not define a standard list of accepted types,
but encourages implementation to respect the semantics for the following list
of tags:

Set [...]:
    A Set tag applied to a list should be converted to an native object with
    "set" semantics: a unordered sequence of unique values. If the input list
    contains repetitions, implementations *should* discard any repeated value.

    Implementations are not required to preserve the order of the elements in a
    ``Set [...]`` when doing round-trips.

Map [(..., ...)]:
    A mapping that preserves ordering of (key, value) pairs. This should be
    tagged over a list of tuples instead of a mapping since Glue mapping are
    not order preserving.

List [...], Array [...], Queue [...], Stack [...], Deque [...]:
    While a list literal should normally be mapped to the default linear
    container of the host language, the above specifications should favor
    the following data structures:

    * List: a singly linked list
    * Array: an array of objects continuously allocated in memory
    * Queue: a queue with efficient FILO semantics
    * Stack: a stack with efficient FIFO semantic
    * Deque: a double ended queue, in which both FILO and FIFO operations are
      efficient

    Users should generally avoid to specify the specific container
    implementation unless data is expected to be used in a way that is only
    efficient for one of those specific data structures.

    Glue implementations should treat List, Array, Queue, Stack, Deque simply
    as *hints* for the most appropriate data structure, but is acceptable to
    de-serialize all of those tags as the same data structure.


Schemas
-------

A Glue Schema is a standard Glue data structure that describes how tags should
be interpreted as types. Notice that the host implementation could attribute
additional semantics to tags, but the definitions on the Schema should take
precedence.

A Schema::

    Schema {
        # Declares the accepted types of an specific tag
        Point = (Int, Int)

        # Simple container types can be declared directly
        Example = {
            list_of_numbers = [Int]
            a_tuple = (String, Point)
            mapping_from_symbols_to_strings = { Symbol: String }
            qual_symbol = QualifiedSymbol
            inner_record = { a = Int, b = Float }
            sub_type = Point
            tagged = Tag Point
        }

        # Glue also accepts variant types (or ADTs).
        UntaggedVariants = [Int, String]
        TaggedVariants = {
            Ok = Int
            Err = String
        }

        # We may declare pseudo-types that defines additional validation
        # over standard types
        small = Validation [ gt 0, le 42 ]
        small_and_even = Validation [ small, divisible_by 2 ]

        # The last type is the implicit root type. Data is a sequence of
        # Person values
        Person = {
            name = String
            age = Int small
            location = Maybe Point
        }
    }

    # The contents may immediately follow the schema.
    # It is deserialized as a list of people
    Person { name = "John", age = 42, location = Just Point (10, 20) }
    Person { name = "Mick", age = 38, location = Just Point (10, 20) }



Variant types
-------------


Builtin validators
------------------

Glue Schema enabled implementations should recognize the following data
validators:


Comparison operators (gt, lt, ge, le, eq, ne):
    They roughtly correspond to the standard >, <, >=, <=, == and != operators.
    For  instance ``gt 42`` accepts all arguments that are greater than 42.
    All operators accepts numbers, dates, times, datetimes, strings and tuples
    (which are compared lexicographically). The other objects only accepts the
    ``eq`` and ``ne`` operators.


Regex (regex):
    This is only used to compare strings: it matches strings against the given
    regular expression.







XML shortcomings
================

XML was the first widespread format for transmitting data on the internet (hence
AJAX standing for asynchronous Javascript and XML, although XML have pretty much
been replaced by JSON nowdays). On the plus side, it has a syntax similar to HTML
which all web developers knew very well. It has, however many issues:

* The verbose and noisy syntax put off many developers.
* A complex grammar that makes the parser large, complicated, possibly inefficient
  and hard to write.
* It is a designed as a document format rather than as a nested data structure
  format. Hence a simple XML blob like:

  .. code-block:: xml

    <person>
        <name>John</name>
        <age>42</age>
    </person>

  actually parses as "<person>", "TEXT(    )", "<name>John</name>", etc. This
  makes the APIs cumbersome since we must decide if we have to ignore text
  fragments between tags or not.
* This way of organizing data does not match any native data structure of any
  mainstream programming language. The only use of a "XML" inspired data
  structure seems to be representing XML documents.
* It is confusing when should we store data inside the tags as content or as tag
  attributes. Should a person be ``<person name="John" age="42">``?
  People tend to use both patterns in very inconsistent ways.
* Data are either string fragments or nested XML blocks. We need a schema or
  some other boilerplate to decide very basic things such as that the contents
  inside the "age" block should be treated as a number and not as the text "42".
* Writing XML schemas is even more painful than writing standard XML.

Overall, XML is a great example of the kind of overengineered and bloated
designs that W3C's design by committee tend to produce.


JSON Shortcomings
=================

JSON was created by Douglas Crawford as a lightweight alternative to XML. It
is designed as a subset of Javascript that matches automatically that language's
native data structures.

JSON is rather minimal and uses the lowest common denominator types of found on
most dynamic languages. This minimalistic approach makes it easy to handle,
however it still has its own shortcommings:

* Does not have support for comments. This simple and inexplicable omission
  makes JSON a poor choice for a lot of useful applications.
* It is easy to read, but can be error prone to edit. That fact that it forbids
  trailing commas for the last item of an array or object means that simple
  refactors like changing the order of items in an object can lead to syntax
  errors.
* It does not have a standard schema specification, hence validation must be
  done in application level usually cannot be shared among different sub-systems.



YAML Shortcomings
=================

YAML is an iteration over the same concepts of JSON. It solves a few of JSON
shortcomings but creates many other ones.

* The language looks simple on the surface, but the grammar is actually so
  complicated that there are very few independent full implementations.
* YAML was designed as a superset of JSON. This is a pointless effort that
  makes the language and tools behave strangely in places. For instance, while
  most people write YAML using the indentation based style, most tools default
  to output YAML using the JSON style of syntax.
* It has or used to have have some very useless and confusing features:
    - There are up to 10 different ways of defining strings!
    - There are also many different ways of escaping characters inside strings.
    - On/Off, Yes/No used to be aliases to True/False (plus their lowercase
      counterparts). Old Syck based implementations still have this!
    - In old implementations, 012 was interpreted in octal to be 10, following
      on Javascript's syntax mistakes.
    - A YAML file can contain several documents.
* The extension mechanism do not fail gracefully and many implementations
  can (or at some point could) be exploited to execute malicious code during
  parsing.
* It is hard to do round trip of YAML documents.

Overall, YAML is a nice format for humans to write and a passable format for
computers to read.



Grammar
=======

Glue grammar in EBNF notation (we treat newline as a token)::

    document    : tagged {NEWLINE tagged}
       
    tagged      : (SYMBOL | QUALIFIED_SYMBOL) expr
       
    expr        : atom
                | tagged
                | tuple
                | list
                | map
                | record
       
    tuple       : OPEN_TUPLE {NEWLINE} values CLOSE_TUPLE
                : OPEN_TUPLE {NEWLINE} CLOSE_TUPLE
       
    list        : OPEN_LIST {NEWLINE} values CLOSE_LIST
                : OPEN_LIST {NEWLINE} CLOSE_LIST
       
    values      : expr {separator values}

    map         : OPEN_MAP {NEWLINE} pairs CLOSE_MAP
                | OPEN_MAP {NEWLINE} CLOSE_MAP
       
    pairs       : pair {separator pairs}
   
    pair        : expr COLON expr
   
    record      : OPEN_MAP assignments CLOSE_MAP

    assignments : assignment
                | assignment separator assignments
    
    assignment  : SYMBOL EQUAL expr
    
    separator   : (NEWLINE | COMMA) {NEWLINE}

    atom        : INTEGER
                | BINARY
                | OCTAL
                | HEXADECIMAL
                | FLOAT
                | SYMBOL
                | STRING
                | BYTES
                | DATE
                | TIME
                | DATETIME
                | URI
                | KEYWORD

Lexer
=====

Here is a list of regular expressions for each Glue token.