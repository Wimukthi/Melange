"""Writes docs/examples.md from the example files: a section for each group, a part for each circuit with its title,
picture and description.  Run it after changing an example; tools/doc_shots.py makes the pictures.

    py -3 -I tools/examples_doc.py
"""
import re
from pathlib import Path

root = Path(__file__).resolve().parent.parent
HEAD = """# Examples

[Documentation](README.md) › Examples

{count} circuits from all areas of electronics. Every example is an ordinary `.ohm` file in the `examples` folder, opened
from the examples browser: press **Ctrl+E**, or choose an area in the **Examples** menu. Each one runs live as soon as it
opens, and its description in the right panel says what to look at and what to change.

![The examples browser: areas on the left, a card with its drawing for each circuit](images/examples-browser.png)

Type to search all of them at once, by title, by what they are about or by a part in them: `amplifier`, `555`, `2N3904`.
The line below the cards says what the chosen circuit shows. The arrow keys choose, **Enter** or a click opens it, **Tab**
goes to the next area and **Esc** closes the browser.

To add your own, save `.ohm` files in `Documents\\Melange\\Examples`; they appear under *My examples*, or under a
group of their own in a subfolder. A file with the same name as a built-in example takes its place.

{index}
"""


def text(line):
    """The rest of a `title` or `description` line, with its escapes undone."""
    body = line.split(' ', 1)[1].strip()
    if body.startswith('"') and body.endswith('"'):
        body = body[1:-1]
    return body.replace('\\n', '\n').replace('\\"', '"').replace('\\\\', '\\')


def anchor(title):
    return re.sub(r'[^\w\- ]', '', title.lower()).replace(' ', '-')


groups = []
for folder in sorted(p for p in (root / 'examples').iterdir() if p.is_dir()):
    circuits = []
    for f in sorted(folder.glob('*.ohm')):
        lines = f.read_text(encoding='utf-8').splitlines()
        title = text(next(l for l in lines if l.startswith('title ')))
        about = text(next(l for l in lines if l.startswith('description ')))
        picture = f'images/examples/{f.stem.split('-', 1)[1]}.png'
        if not (root / 'docs' / picture).exists():
            print('no picture:', f.stem)
        circuits.append(f'### {title}\n\n![{title}]({picture})\n\n{about}\n\nFile: `{f.relative_to(root).as_posix()}`\n')
    groups.append((folder.name.split('-', 1)[1], circuits))

index = '\n'.join(f'- [{name}](#{anchor(name)}): {len(c)}' for name, c in groups)
page = HEAD.format(count=sum(len(c) for _, c in groups), index=index)
for name, circuits in groups:
    page += f'\n## {name}\n\n' + '\n'.join(circuits)
(root / 'docs' / 'examples.md').write_text(page, encoding='utf-8', newline='\n')
