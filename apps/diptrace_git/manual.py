"""Render the command help at build time and install its HTML for Git."""
from html import escape
import os
from pathlib import Path
import subprocess
import sys

from .arguments import DESCRIPTION, build_parser
from .files import atomic_write
from .git import native_git_path


HTML_MANUAL = Path(__file__).with_name('git-diptrace.html')
_HTML_GENERATOR = '<meta name="generator" content="diptracelib Git manual">'


def write_manuals(directory):
    # Use fixed-width, uncolored help for both formats.
    os.environ['COLUMNS'] = '80'
    os.environ['NO_COLOR'] = '1'
    os.environ.pop('FORCE_COLOR', None)
    parser, commands = build_parser()
    overview = parser.format_help()
    sections = [(name, command.format_help()) for name, command in commands.items()]

    html = ['<!doctype html>', '<html lang="en">', '<meta charset="utf-8">',
            _HTML_GENERATOR, '<title>git-diptrace manual</title>', '<h1>git-diptrace</h1>',
            '<pre>' + escape(overview) + '</pre>']
    man = ['.TH GIT-DIPTRACE 1', '.SH NAME', r'git-diptrace \- ' + DESCRIPTION,
           '.SH USAGE', '.nf', _roff(overview), '.fi']
    for name, text in sections:
        html.extend([f'<h2 id="{name}">{name}</h2>', '<pre>' + escape(text) + '</pre>'])
        man.extend([f'.SH {name.upper()}', '.nf', _roff(text), '.fi'])
    guide = 'https://github.com/stg/diptrace_library/blob/master/apps/diptrace_git/README.md'
    html.extend([f'<p><a href="{guide}">DipTrace Git workflow guide</a></p>', '</html>'])
    man.extend(['.SH SEE ALSO', 'git(1), git-help(1)', guide])

    directory.mkdir(parents=True, exist_ok=True)
    for name, lines in (('git-diptrace.html', html), ('git-diptrace.1', man)):
        (directory / name).write_text('\n'.join(lines) + '\n', encoding='utf-8', newline='\n')


def _roff(text):
    return '\n'.join(r'\&' + line.replace('\\', r'\e').replace('-', r'\-') for line in text.splitlines())


def install_html(executable, directory):
    """Install just our page into the Git installation's configured HTML directory."""
    if not HTML_MANUAL.is_file():
        raise FileNotFoundError('The HTML manual is included in the diptracelib wheel')
    data = HTML_MANUAL.read_bytes()
    config = subprocess.run([executable, 'config', '--get', 'help.htmlPath'],
                            cwd=directory, capture_output=True)
    if config.returncode == 1:
        output = subprocess.check_output([executable, '--html-path'], cwd=directory)
    elif config.returncode == 0:
        output = config.stdout
    else:
        raise ValueError(config.stderr.decode('utf-8', errors='replace').strip()
                         or 'Git could not read help.htmlPath')
    if b'://' in output:
        raise ValueError('Git help.htmlPath points to a URL')
    if not output.rstrip(b'\r\n'):
        raise ValueError('Git has no HTML help directory')

    help_dir = native_git_path(output, executable, directory)
    if not help_dir.is_absolute():
        # Git help reads repository-relative configuration from the worktree root.
        root = subprocess.run([executable, 'rev-parse', '--show-toplevel'],
                              cwd=directory, capture_output=True)
        if root.returncode == 0:
            directory = native_git_path(root.stdout, executable, directory)
        help_dir = directory / help_dir
    if not help_dir.is_dir():
        raise FileNotFoundError(f'Git HTML help directory does not exist: {help_dir}')
    target = help_dir / HTML_MANUAL.name
    if target.is_symlink() or target.exists() and _HTML_GENERATOR.encode() not in target.read_bytes():
        raise FileExistsError(f'Git manual already exists at {target}. Diptracelib only updates its own page.')
    if atomic_write(target, data) and os.name != 'nt':
        target.chmod(0o644)
    return target


if __name__ == '__main__':
    _, output_directory = sys.argv
    write_manuals(Path(output_directory))
