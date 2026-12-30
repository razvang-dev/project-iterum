"""Headless desktop release contracts, no display or firmware required."""
import ast
from pathlib import Path
import sys
from unittest.mock import patch,Mock
from types import SimpleNamespace
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
import texts, storage_client, iterum_launcher
sys.path.insert(0,str(root))
import readme as readme_builder

readme=texts.readme_document(root)
assert 'Version v0.51.1-internal for Windows and Linux' in readme
assert '## Game Mode' in readme and '## Automatic MMC identity and ECP compatibility' in readme
assert '## Credits' in readme and '## Changelog' in readme and '### v0.51.1-internal' in readme
rows=list(texts.document_lines(readme))
assert sum(s=='Changelog' for s,t in rows)==1
assert any(s=='Game Mode' and t=='version' for s,t in rows)
assert any(s=='v0.51.1-internal' and t=='version' for s,t in rows)
# The renderer keeps every substantive source line, stripping only structural presentation markers.
expected=[]
for line in readme.splitlines():
    if line.lstrip().startswith('```'):continue
    if line.startswith('#'):line=line.split(' ',1)[1]
    elif line.startswith('- '):line='• '+line[2:]
    elif line.startswith('> '):line=line[2:]
    expected.append(line)
assert [s for s,t in rows]==expected
p=root/'tools/iterum_launcher.py'
source=p.read_text();ast.parse(source)
help_menu=source.split("h=menu('Help')",1)[1].split('self.file_menu.configure',1)[0]
assert help_menu.count('h.add_command')==1 and "label='About ITERUM...'" in help_menu
assert 'readme_document(BASE)' in source and "return self.text_window('About ITERUM',doc)" in source
assert "p.add_checkbutton(label='Game Mode'" in source
assert "VERSION='v0.51.1-internal'" in source
with patch.object(storage_client,'os',SimpleNamespace(name='nt')),patch.object(storage_client.subprocess,'CREATE_NO_WINDOW',0x08000000,create=True):
    assert storage_client.background_process_options()=={'creationflags':0x08000000}
with patch.object(storage_client,'os',SimpleNamespace(name='posix')):
    assert storage_client.background_process_options()=={}
assert (root/'tools/storage_client.py').read_text().count('**background_process_options()')==3
assert '**background_process_options()' in source
assert '**background_process_options()' in (root/'tools/maintenance.py').read_text()
print('Desktop Help, complete README, Game Mode availability and Windows subprocess flags PASS')

for platform in ('windows','linux'):
    doc=readme_builder.generate(platform)
    assert f'Version v0.51.1-internal for {platform.title()}' in doc
    assert 'Version v0.51.1-internal for Windows and Linux' not in doc
    assert '## Special thanks\n\nMichael Fitzmayer for his NEM-4 research and DSP firmware.' in doc
    assert '## Credits\n\n**RazvanG**: research, development and FastBoot™.' in doc
    assert 'contains this entire README' not in doc and 'includes the complete README' not in doc
    assert '## Automatic MMC identity and ECP compatibility' in doc and '### v0.48-internal' in doc
    assert 'ROM Browse dialogs' in doc
    lines=list(texts.document_lines(doc))
    spans=[s for line,tag in lines for s in texts.document_spans(line,tag)]
    github=[(label,url) for label,style,url in spans if url=='https://github.com/razvang-dev']
    assert github==[('github.com/razvang-dev','https://github.com/razvang-dev')],github
    assert sum(label.count('github.com/razvang-dev') for label,style,url in spans)==1
    if platform=='windows':
        assert 'Linux' not in doc.split('## Changelog')[0] and 'Iterum_Launcher.sh' not in doc # release notes may name it
        assert '%LOCALAPPDATA%' in doc and '~/.config/ITERUM' not in doc
    else:
        assert '%LOCALAPPDATA%' not in doc and '~/.config/ITERUM' in doc
    assert (root.parent.parent/platform.title()/'README.md').read_text(encoding='utf8')==doc

# Exercise the actual window renderer with mocked Tk widgets, including
# clicking the author link. This tests its output, not a separate renderer.
w,t,bar,button=Mock(),Mock(),Mock(),Mock()
with patch.object(iterum_launcher.tk,'Toplevel',return_value=w),patch.object(iterum_launcher.tk,'Text',return_value=t),patch.object(iterum_launcher.ttk,'Scrollbar',return_value=bar),patch.object(iterum_launcher.ttk,'Button',return_value=button),patch.object(iterum_launcher.webbrowser,'open') as browser:
    iterum_launcher.Launcher.text_window(Mock(),'About ITERUM',readme_builder.generate('windows'))
    text=''.join(c.args[1] for c in t.insert.call_args_list)
    assert text.count('github.com/razvang-dev')==1
    assert 'https://github.com/razvang-dev' not in text
    assert 'Version v0.51.1-internal for Windows' in text
    assert 'Special thanks\n\nMichael Fitzmayer for his NEM-4 research and DSP firmware.' in text
    matches=[c for c in t.insert.call_args_list if c.args[1]=='github.com/razvang-dev']
    link=matches[0].args[2][-1]
    handler=next(c.args[2] for c in t.tag_bind.call_args_list if c.args[:2]==(link,'<Button-1>'))
    handler(None); browser.assert_called_once_with('https://github.com/razvang-dev')
print('Platform READMEs, exact displayed About content and working author hyperlink PASS')
