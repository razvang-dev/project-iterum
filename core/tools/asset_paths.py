"""Portable firmware and card paths, plus independent Browse directory history."""
from pathlib import Path

class AssetPaths:
    KINDS = ('firmware', 'rom')

    def __init__(self, base, saved=None):
        self.base = Path(base).resolve()
        self.last = {}
        if isinstance(saved, dict):
            for kind in self.KINDS:
                value = saved.get(kind)
                if isinstance(value, str) and value:
                    self.last[kind] = self.reference(value)

    def absolute(self, value):
        """Resolve relative references against the application, not a dialog's cwd."""
        if not value:
            return ''
        p = Path(value)
        return str((p if p.is_absolute() else self.base / p).resolve())

    def reference(self, value):
        """Use portable forward-slash paths inside the bundle; retain external files."""
        if not value:
            return ''
        p = Path(self.absolute(value))
        try:
            return p.relative_to(self.base).as_posix()
        except ValueError:
            # A deliberately selected external file may live on another drive.
            return str(p)

    def initialdir(self, kind):
        if kind not in self.KINDS:
            raise ValueError('Unknown asset folder')
        last = self.last.get(kind)
        if last:
            previous = Path(self.absolute(last))
            if previous.is_dir():
                return str(previous)
        local = self.base / kind
        try:
            local.mkdir(exist_ok=True)
        except OSError:
            pass
        return str(local if local.is_dir() else self.base)

    def remember(self, kind, value, directory=False):
        """Only remember a confirmed selection, not a cancelled dialog."""
        if kind not in self.KINDS:
            raise ValueError('Unknown asset folder')
        if value:
            p = Path(self.absolute(value))
            self.last[kind] = self.reference(p if directory else p.parent)
        return self.reference(value)
