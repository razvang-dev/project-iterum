"""Portable paths and Browse behavior (no Windows display or firmware required)."""
from pathlib import Path
from tempfile import TemporaryDirectory
from types import SimpleNamespace
from unittest.mock import patch, Mock
import sys
import tkinter as tk
root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
from asset_paths import AssetPaths
from iterum_launcher import AssetVar, Launcher, filedialog

with TemporaryDirectory(prefix='ITERUM portable ') as work:
    base=Path(work)/'ITERUM'
    base.mkdir()
    a=AssetPaths(base)
    assert Path(a.initialdir('firmware'))==base/'firmware'
    assert Path(a.initialdir('rom'))==base/'rom'
    name='firmware/nokia n-gage qd (rh-29) v4.10/rh2941.0c1'
    f=base/name
    f.parent.mkdir();f.touch()
    card=base/'rom'/'Gămes'/'card.img';card.parent.mkdir();card.touch()
    # Exercise actual Browse methods, saving history only for successful selections.
    obj=SimpleNamespace(assets=a,save_settings=Mock())
    obj.asset_browse=lambda *args,**kwargs: Launcher.asset_browse(obj,*args,**kwargs)
    with patch.object(filedialog,'askopenfilename',return_value=str(f)) as dialog:
        assert obj.asset_browse('firmware')==name
        assert Path(dialog.call_args.kwargs['initialdir'])==base/'firmware'
        obj.save_settings.assert_called_once()
    with patch.object(filedialog,'askopenfilename',return_value=str(card)) as dialog:
        assert Launcher.browse_card_file(obj)=='rom/Gămes/card.img'
        assert Path(dialog.call_args.kwargs['initialdir'])==base/'rom'
    assert a.last=={'firmware': 'firmware/nokia n-gage qd (rh-29) v4.10', 'rom':'rom/Gămes'}
    assert obj.save_settings.call_count==2
    with patch.object(filedialog,'askopenfilename',return_value='') as dialog:
        assert obj.asset_browse('firmware')==''
        assert Path(dialog.call_args.kwargs['initialdir'])==f.parent
        assert obj.save_settings.call_count==2
    with patch.object(filedialog,'askdirectory',return_value=str(card.parent)):
        assert obj.asset_browse('rom',directory=True)=='rom/Gămes'
    t=tk.Tcl()
    v=AssetVar(a,master=t)
    v.set(f)
    assert tk.StringVar.get(v)==name and v.get()==str(f)
    t.setvar(v._name,name)
    assert v.get()==str(f)
    external=Path(work)/'external';external.mkdir()
    outside=external/'phone.bin';outside.touch()
    assert a.reference(outside)==str(outside) and a.absolute(str(outside))==str(outside)
    # Local saved references carry to a different installation path, including
    # directory history. Missing remembered directories reset to defaults.
    new=Path(work)/'Moved ITERUM';base.rename(new)
    b=AssetPaths(new,a.last)
    assert b.absolute(name)==str(new/name)
    assert (new/name).is_file()
    assert Path(b.initialdir('firmware'))==(new/name).parent
    assert Path(b.initialdir('rom'))==new/'rom/Gămes'
    b.last['rom']='rom/missing'
    assert Path(b.initialdir('rom'))==new/'rom'
    assert b.reference('')=='' and b.absolute('')==''
print('Portable path display, native resolution, independent persisted Browse history, cancel and relocated bundle PASS')
