"""Convert a schematic, board, component library or pattern library."""
import argparse

from diptracelib import ConversionReport, read, write


def convert(source, target, *, version=None):
    report = ConversionReport()
    # The input contents select the reader. The suffix selects the writer,
    # and the document determines which family's ASC to write.
    design = read(source, report=report)
    write(design, target, version=version, report=report)
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('input')
    parser.add_argument('output')
    parser.add_argument('--version', help='Output schema or release, such as 52 or 5.3.5.1')
    args = parser.parse_args()
    version = args.version
    if version is not None and version.isdecimal():
        version = int(version)
    for notice in convert(args.input, args.output, version=version).notices:
        print(notice.severity, notice.operation, notice.message)
