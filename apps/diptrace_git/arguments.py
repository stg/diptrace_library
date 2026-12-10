"""Command syntax shared by the CLI and the manual build."""
import argparse
from pathlib import Path

from ..common.cli import add_report_argument


DESCRIPTION = 'Track generated DipTrace artifacts with ordinary Git commands.'


def build_parser():
    parser = argparse.ArgumentParser(
        prog='git diptrace', description=DESCRIPTION,
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="Examples:\n  git diptrace init\n  git diptrace enable '*.dch'\n  git diptrace check --report-level info",
    )
    parser.add_argument('--repo', type=Path, default=Path('.'), help='target Git working directory')
    add_report_argument(parser, show_progress=False)
    commands = parser.add_subparsers(dest='command', required=True)
    public = {}

    def command(name, help):
        public[name] = commands.add_parser(name, help=help, description=help)
        return public[name]

    init = command('init', 'Install local integration and bootstrap existing companions.')
    init.add_argument('--text-format', choices=('xml', 'asc'), help='text format for new companions')
    init.add_argument('--fallback-earlier', action='store_const', const=True, default=None,
                      help='allow reconstruction in an earlier supported binary version')
    init.add_argument('--migrate', action='store_true', help='migrate legacy artifacts and existing selection')
    for name in ('enable', 'disable'):
        cmd = command(name, f'{name.capitalize()} designs matched by Git pathspecs.')
        cmd.add_argument('pathspecs', nargs='+', help='quoted Git pathspecs relative to the repository root')
        if name == 'enable':
            cmd.add_argument('--untrack', action='store_true',
                             help='migrate already tracked native files, keeping local files')
    command('selection', 'Show ordered enable and disable pathspecs.')
    for name, description in (
        ('sync', 'Synchronize selected designs.'),
        ('export', 'Regenerate artifacts from native designs.'),
        ('rebuild', 'Rebuild native designs from their text companions.'),
        ('check', 'Preview synchronization changes.'),
    ):
        cmd = command(name, description)
        cmd.add_argument('--verify', action='store_true', help='check contents even when file metadata is unchanged')
        cmd.add_argument('files', nargs='*', help='selected native or artifact paths relative to the repository')
        if name != 'check':
            cmd.add_argument('--stage', action='store_true', help='stage generated artifacts')
            cmd.add_argument('--untrack', action='store_true', help='untrack native files, keeping local copies')
        if name in ('export', 'rebuild'):
            cmd.add_argument('--force', action='store_true', help='prefer this direction for explicitly named files')
    command('uninstall', 'Restore prior Git settings and keep designs and artifacts.')
    command('commit', 'Synchronize and stage artifacts, then run git commit.')
    command('install-help', 'Install the browser manual for the Git executable on PATH.')
    commands.metavar = '{' + ','.join(public) + '}'

    hook = commands.add_parser('hook')
    hook.add_argument('name', choices=('pre-commit', 'post-checkout', 'post-merge', 'post-rewrite', 'post-index-change'))
    hook.add_argument('arguments', nargs=argparse.REMAINDER)
    monitor = commands.add_parser('monitor')
    monitor.add_argument('arguments', nargs=argparse.REMAINDER)
    filter_cmd = commands.add_parser('filter')
    filter_cmd.add_argument('mode', choices=('clean', 'smudge'))
    filter_cmd.add_argument('path')
    for cmd in (*public.values(), hook, monitor, filter_cmd):
        add_report_argument(cmd, default=argparse.SUPPRESS, show_progress=False)
    return parser, public
