"""Shared import/export diagnostics distinguish normalization from meaningful loss."""
from dataclasses import dataclass, field


@dataclass(frozen=True)
class ConversionNotice:
    rule: str
    destination: str
    message: str
    paths: tuple[str, ...] = ()
    recoverability: str = 'not preserved in destination'
    severity: str = 'warning'
    operation: str = 'export'
    file: str | None = None
    label: str | None = None

    def __post_init__(self):
        if self.severity not in ('info', 'warning', 'error'):
            raise ValueError('conversion severity must be info, warning or error')
        if self.operation not in ('import', 'export'):
            raise ValueError('conversion operation must be import or export')

    @property
    def format(self):
        """Input or output format; destination remains a compatible alias."""
        return self.destination


class ConversionWarning(UserWarning):
    def __init__(self, notice):
        self.notice = notice
        count = f' ({len(notice.paths)} records)' if notice.paths else ''
        super().__init__(f'{notice.destination}: {notice.message}{count} [{notice.rule}]')


@dataclass
class ConversionReport:
    """Ordered diagnostics; collection suppresses automatic Python warnings.

    An error is recorded before its original exception is raised. Collecting a
    report never permits invalid input or output to continue.
    """
    notices: list[ConversionNotice] = field(default_factory=list)

    def clear(self) -> None:
        """Discard collected notices before starting another operation or batch."""
        self.notices.clear()

    @property
    def infos(self):
        return [notice for notice in self.notices if notice.severity == 'info']

    @property
    def warnings(self):
        return [notice for notice in self.notices if notice.severity == 'warning']

    @property
    def errors(self):
        return [notice for notice in self.notices if notice.severity == 'error']


# One report type for both operations. Keep the established export spelling.
ExportReport = ConversionReport
ImportReport = ConversionReport
