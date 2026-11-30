"""Ordered ASC/XML inspection data with no editable document state."""
from .query import select
from .syntax_values import Value, _valid_element_name


class SourceElement:
    """A syntax record with ordered children, values and optional locations."""

    __slots__ = ('_kind', '_items', '_parent', '_ordinal', '_annotations', 'source')

    def __init__(self, kind, *values):
        self._kind = kind
        self._items = [Value.of(value) for value in values]
        self._parent = None
        self._ordinal = 0
        self._annotations = None
        self.source = None

    @property
    def kind(self):
        return self._kind

    @property
    def parent(self):
        return self._parent

    @property
    def annotations(self):
        return {} if self._annotations is None else self._annotations.copy()

    @property
    def items(self):
        return tuple(self._items)

    @property
    def arguments(self):
        return tuple(item for item in self._items if isinstance(item, Value))

    @property
    def values(self):
        return tuple(value.value for value in self.arguments)

    @property
    def path(self):
        parts = []
        node = self
        while node.parent is not None:
            parts.append(f'{node.kind}[{node._ordinal}]')
            node = node.parent
        return '/' + '/'.join(reversed(parts))

    def _append_import(self, node):
        node._parent = self
        self._items.append(node)
        return node

    def children(self, kind=None):
        return [item for item in self._items
                if isinstance(item, SourceElement) and (kind is None or item.kind == kind)]

    def child(self, kind):
        return next((item for item in self._items
                     if isinstance(item, SourceElement) and item.kind == kind), None)

    def walk(self, *, include_self=False):
        stack = [self] if include_self else self.children()[::-1]
        while stack:
            node = stack.pop()
            yield node
            stack.extend(reversed(node.children()))

    def descendants(self, kind=None):
        return [node for node in self.walk() if kind is None or node.kind == kind]

    def select(self, path):
        return select(self, path)

    def one(self, path):
        matches = self.children(path) if _valid_element_name(path) else self.select(path)
        if len(matches) != 1:
            raise LookupError(f'expected one match for {path!r}, found {len(matches)}')
        return matches[0]

    def scalar(self, name, default=None, *, occurrence=0):
        matches = self.children(name)
        if occurrence >= len(matches):
            return default
        node = matches[occurrence]
        if node.children():
            raise ValueError(f'{node.path} is a container, not a scalar field')
        values = node.values
        return values[0] if len(values) == 1 else values


class SourceDocument:
    """An explicit lexical view of a supplied ASC or XML document."""

    __slots__ = ('representation', 'root', 'metadata')

    def __init__(self, *, representation):
        self.representation = representation
        self.root = SourceElement('')
        self.metadata = {}

    def _index_children(self):
        pending = [self.root]
        while pending:
            node = pending.pop()
            children = node.children()
            counts = {}
            for child in children:
                counts[child.kind] = child._ordinal = counts.get(child.kind, 0) + 1
            pending.extend(children)

    def select(self, path):
        return self.root.select(path)

    def one(self, path):
        return self.root.one(path)
