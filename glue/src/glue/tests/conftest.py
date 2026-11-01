import collections
import os

import pytest

BASE_DIR = os.path.dirname(__file__)

LineData = collections.namedtuple('LineData', ['data', 'file', 'lineno'])


def get_files(which):
    examples = collections.OrderedDict()

    for file in os.listdir(os.path.join(BASE_DIR, which)):
        if not file.endswith('glue'):
            continue

        with open(os.path.join(BASE_DIR, which, file)) as F:
            examples[file[:-5]] = F.read()

    return examples


def get_documents(files):
    documents = []
    for path, data in files.items():
        if data.startswith('# One document per line'):
            for i, line in enumerate(data.splitlines()):
                if line.startswith('#'):
                    continue
                documents.append(LineData(line, path, i))
        elif data.startswith('# One document per paragraph'):
            _, _, data = data.partition('\n')
            for i, paragraph in enumerate(data.split('\n\n')):
                documents.append(LineData(paragraph, path, i))
        else:
            documents.append(LineData(data, path, 0))
    return tuple(documents)


#
# File/documents fixtures
#
@pytest.fixture(scope='session')
def good_files():
    return get_files('good')


@pytest.fixture(scope='session')
def good_documents(good_files):
    return get_documents(good_files)


@pytest.fixture(scope='session')
def bad_files():
    return get_files('bad')


@pytest.fixture(scope='session')
def equivalent_files():
    return get_files('equivalent')


@pytest.fixture(scope='session')
def bad_lex_files():
    return get_files('bad_lex')
