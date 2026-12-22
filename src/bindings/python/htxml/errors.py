"""Exceptions raised by htxml."""


class ParseError(ValueError):
    """The markup could not be parsed. `offset` counts UTF-8 bytes; `line` and `column` start at 1."""

    def __init__(self, message: str, line: int, column: int, offset: int) -> None:
        super().__init__(f"{message} (line {line}, column {column})")
        self.message = message
        self.line = line
        self.column = column
        self.offset = offset
