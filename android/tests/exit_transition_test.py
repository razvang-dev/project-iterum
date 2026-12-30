"""Source-level shutdown ordering guard (does not simulate Android transitions)."""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1] / "app/src/org/iterum/ngage"
main = (root / "MainActivity.java").read_text()
sheet = (root / "Sheet.java").read_text()

def block(source, name):
    start = re.search(r"(?m)^\s*(?:@Override\s+)?(?:(?:private|public|protected)\s+)?(?:static\s+)?[\w<>]+\s+" + re.escape(name) + r"\([^)]*\)\s*\{", source)
    assert start, name
    braces = 1
    for pos in range(start.end(), len(source)):
        if source[pos] == "{":
            braces += 1
        elif source[pos] == "}":
            braces -= 1
            if not braces:
                return source[start.end():pos]
    raise AssertionError(name)

# Exit stays in the current sheet, and an opaque activity replaces the
# keypad before the worker can close the task.
exit_body = block(main, "exitApp")
assert "if (busy || exiting) return;" in exit_body
assert "leaveMenu()" not in exit_body and ".dismiss()" not in exit_body
assert exit_body.index("exiting = true") < exit_body.index("sheet.closing()")
assert exit_body.index("sheet.closing()") < exit_body.index("coverExit()") < exit_body.index("phone.stop()") < exit_body.index("finishAndRemoveTask()")
assert "busy = false" not in exit_body
assert "setBackgroundColor(Look.BACK)" in block(main, "coverExit")
assert "setContentView(cover)" in block(main, "coverExit")
assert '"Exit", this::askExit' in block(main, "gameMenu")
ask = block(main, "askExit")
assert "Exit Project ITERUM?" in ask and 'setNegativeButton("Cancel", null)' in ask and "exitApp()" in ask
assert "new AlertDialog.Builder(" not in main  # every prompt has the same buttons
assert '-> exitApp()' in block(main, "leave")
assert "if (exiting" in block(main, "free")
assert "if (exiting" in block(main, "games")
assert "if (exiting" in block(main, "status")
assert "if (exiting" in block(main, "playing")
assert "if (exiting) coverExit()" in block(main, "onCreate")
assert "if (exiting) { if (exitReady) finishAndRemoveTask(); return; }" in block(main, "onStart")
assert "exiting = exitReady = busy = false" in block(main, "onDestroy")
assert "if (!exiting)" in block(main, "onBackPressed")
assert "closing = true" in block(sheet, "closing")
assert 'footer.setText("Saving...")' in block(sheet, "closing")
assert "closing || super.dispatchTouchEvent(event)" in block(sheet, "dispatchTouchEvent")
assert "closing || super.dispatchKeyEvent(event)" in block(sheet, "dispatchKeyEvent")
assert "if (closing) return" in block(sheet, "onBackPressed")
print("Exit transition source checks PASS")
