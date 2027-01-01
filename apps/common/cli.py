"""Consistent terminal messages without making the library print anything."""
from collections import Counter
import sys


LEVELS = {"info": 0, "warning": 1, "error": 2}
PROCESSING_ERRORS = (OSError, ValueError, TypeError, LookupError, RuntimeError)


def version_argument(value):
    """Keep schema numbers numeric and application releases as text.

    The selected adapter decides which versions exist; command-line parsing
    only preserves the two kinds of version selector it accepts.
    """
    return int(value) if value.isascii() and value.isdecimal() else value


def add_report_argument(parser, *, default="warning", show_progress=True):
    help_text = "minimum reporting level (default: warning)"
    if show_progress:
        help_text += "; progress remains visible"
    parser.add_argument("--report-level", choices=LEVELS, default=default, help=help_text)


class Console:
    """Filter diagnostics, leaving progress and completion messages visible.

    Informational output goes to stdout; warnings and errors go to stderr.
    Argument syntax and usage errors remain argparse's responsibility.
    """

    def __init__(self, report_level="warning", *, summarize_notices=False):
        self.minimum = LEVELS[report_level]
        self.summarize_notices = summarize_notices

    def _write(self, level, message):
        stream = sys.stdout if level == "info" else sys.stderr
        print(f"{level.capitalize()}: {message}", file=stream, flush=True)

    def info(self, message):
        """Show an ordinary progress or completion message."""
        self._write("info", message)

    def diagnostic(self, severity, message):
        if LEVELS[severity] >= self.minimum:
            self._write(severity, message)

    def report(self, report, *, include_errors=True):
        groups = Counter() if self.summarize_notices else None
        for notice in report.notices:
            severity = notice.severity
            severity = severity if isinstance(severity, str) else severity.name
            if LEVELS[severity] < self.minimum or (severity == "error" and not include_errors):
                continue
            source = notice.label or notice.file
            message = f"{source}: {notice.message}" if source else notice.message
            if groups is None:
                self.diagnostic(severity, message)
            else:
                groups[severity, notice.rule, message] += 1
        if groups is not None:
            for (severity, _, message), count in groups.items():
                self.diagnostic(severity, f"{message} ({count} notices)" if count > 1 else message)

    def failure(self, action, error, *, report=None):
        # A report's terminal error describes the exception about to be shown.
        # Retain preceding notices without printing that same failure twice.
        if report is not None:
            self.report(report, include_errors=False)
        self.diagnostic("error", f"{action}: {error}")
        return 1
