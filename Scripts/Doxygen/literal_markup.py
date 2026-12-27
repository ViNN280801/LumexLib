"""Keep formulas and inline C++ examples literal in Doxygen."""

import re

# Keep the source line count intact. A formula can span two comment lines.
# Fenced Markdown examples already have literal contents.
_LITERAL = re.compile(
    r"(?P<fence>^`{3}[^\n]*\n.*?^`{3}[ \t]*$)"
    r"|(?P<math>\$\$.+?\$\$)"
    r"|(?<!`)`[^`\n]+`(?!`)",
    re.MULTILINE | re.DOTALL,
)


def _escape(match):
    text = match.group()
    if match.group("fence"):
        return text
    if match.group("math"):
        # Keep the literal TeX, including a leading plus on continuation lines.
        return re.sub(r"(?m)^(\s*\*\s+)\+ ", r"\1\\+ ", text.replace("\\", "\\\\"))
    # Doxygen 1.8 reads the suffix of Tag<T>::type as a link request.
    # It also parses quotes and hex escapes in code as markup. Its Markdown
    # parser would double the backslash of an escaped scope operator.
    if not re.search(r"(?<=\W)::|'[^']+'|\\[a-zA-Z]", text):
        return text
    code = text[1:-1].replace("\\", "\\\\")
    code = code.replace("<", r"\<").replace(">", r"\>").replace("::", r"\::")
    # Inside <tt>, Doxygen also treats #x in a format specifier as a link.
    code = code.replace("#", r"\#")
    return "<tt>" + code + "</tt>"


def escape_literals(text):
    return _LITERAL.sub(_escape, text)
