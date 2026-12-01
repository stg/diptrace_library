"""Convert any supported schematic input using optional settings and reports."""
import argparse
from pathlib import Path

from diptracelib import ConversionReport, export_context, read, write


def convert(source, destination, *, version=None, units=None):
    report = ConversionReport()
    design = read(source, family='schematic', report=report)
    kind = Path(destination).suffix.lower().lstrip('.')
    context = export_context(kind, family='schematic', units=units) if units is not None else None
    write(design, destination, version=version, context=context, report=report)
    for notice in report.notices:
        print(notice.severity, notice.operation, notice.format, notice.message)
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input')
    parser.add_argument('output')
    parser.add_argument('--version', type=int, help='Output schema version. Omit to use the adapter default.')
    parser.add_argument('--units', choices=('mm', 'mil', 'inch'))
    args = parser.parse_args()
    convert(args.input, args.output, version=args.version, units=args.units)
