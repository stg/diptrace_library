"""Convert DipTrace design files between formats or supported output versions."""
import argparse
from pathlib import Path

import diptracelib as lib
from ..common.cli import Console, PROCESSING_ERRORS, add_report_argument, version_argument
from ..common.paths import require_distinct_paths
from .context import read_settings


def output_format(target: Path, version=None, *, family, api=lib):
    """Ask the destination adapter about support; keep no app version list."""
    target_format = api.format_capabilities(target.suffix, family=family)
    return target_format.format, target_format.output_version(version)


def _save_conversion(design, target, *, format, version, context, report, api):
    """Let the library's file writer handle output and reporting."""
    target.parent.mkdir(parents=True, exist_ok=True)
    api.write(design, target, format=format, version=version,
              context=context, report=report, label=str(target))
    return design


def convert(source: Path, target: Path, *, version=None, context=None, report=None, api=lib):
    """Read once, detect the family, and write the requested output."""
    source, target = Path(source), Path(target)
    require_distinct_paths(source, target)
    design = api.read(source, report=report)
    target_format, version = output_format(target, version, family=api.document_family(design), api=api)
    return _save_conversion(design, target, format=target_format, version=version,
                            context=context, report=report, api=api)


def main(argv=None, *, api=lib) -> int:
    parser = argparse.ArgumentParser(prog="diptrace_convert", description=__doc__)
    parser.add_argument("input", type=Path, help="design to read; content identifies its format")
    parser.add_argument("output", type=Path, help="design to write; extension selects its format")
    parser.add_argument("--version", type=version_argument,
                        help="destination schema or application version; defaults to the library's output version")
    parser.add_argument("--context", type=Path, help="optional export overrides in JSON")
    parser.add_argument(
        "--windows-fonts", action="store_true",
        help="measure system-font text with the Windows font provider",
    )
    add_report_argument(parser)
    args = parser.parse_args(argv)
    console = Console(args.report_level)

    try:
        require_distinct_paths(args.input, args.output)
        # Input is detected from its content. Check only the destination here;
        # ASC's family comes from the imported document rather than its suffix.
        if args.output.suffix.lower() != '.asc':
            api.format_capabilities(args.output.suffix)
        settings = read_settings(args.context)
        windows_fonts = settings.pop('windows_fonts', False)
        if type(windows_fonts) is not bool:
            raise ValueError('windows_fonts must be a boolean')
        layout = api.font_layout(settings.pop('text_layout', None), windows_fonts=args.windows_fonts or windows_fonts)
    except PROCESSING_ERRORS as error:
        parser.error(str(error))

    report = api.ConversionReport()
    try:
        design = api.read(args.input, text_layout=layout, report=report)
    except PROCESSING_ERRORS as error:
        return console.failure("conversion failed", error, report=report)

    try:
        family = api.document_family(design)
        target_format, version = output_format(args.output, args.version, family=family, api=api)
        if layout is not None:
            settings['text_layout'] = layout
        context = api.export_context(target_format, family=family, **settings) if settings else None
    except PROCESSING_ERRORS as error:
        parser.error(str(error))

    try:
        _save_conversion(design, args.output, format=target_format, version=version,
                         context=context, report=report, api=api)
    except PROCESSING_ERRORS as error:
        return console.failure("conversion failed", error, report=report)

    console.report(report)
    console.info(f"Wrote {args.output}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
