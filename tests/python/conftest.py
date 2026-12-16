# SPDX-License-Identifier: CeCILL-2.1
# Copyright (C) 2010-2026 Fabien Bessy

LEAK_TEST_MODULE = "test_leaks"


def pytest_collection_modifyitems(items):
    """The test of the leaks looks at everything that the other tests have done: it is the last."""
    others = [item for item in items if item.module.__name__.split(".")[-1] != LEAK_TEST_MODULE]
    last = [item for item in items if item.module.__name__.split(".")[-1] == LEAK_TEST_MODULE]

    items[:] = others + last
