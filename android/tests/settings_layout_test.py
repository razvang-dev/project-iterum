"""Source-level guard for the Game Mode settings hierarchy and persisted choices.

Run with Python 3; this does not require Android or simulate touchscreen behavior.
"""
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
main = (root / "app/src/org/iterum/ngage/MainActivity.java").read_text()
phone = (root / "app/src/org/iterum/ngage/Phone.java").read_text()

def method(name):
    match = re.search(r"    private [^\n]+\b" + re.escape(name) + r"\([^\n]*\) \{", main)
    assert match, name
    end = main.find("\n    }", match.end())
    assert end > match.end(), name
    return main[match.start():end]

def rows(body):
    return re.findall(r'\.(?:row|toggle)\("([^"]+)"', body)

game_menu = method("menu").split("; return;")[0]
assert rows(game_menu) == ["Game Mode", "Hardware", "Reset", "Debugging", "Changelog", "About"]
hardware = method("hardware")
assert rows(hardware) == ["Display", "Sound", "Keypad vibration", "CPU clock speed", "RAM capacity", "Battery"]
assert 'if (!phone.gameMode()) s.row("Battery"' in hardware
sound = method("soundSettings")
assert rows(sound) == ["Sound playback", "Audio output"]
assert 'page("Sound", this::hardware)' in sound
assert 'putBoolean("sound", on)' in sound
assert 'putBoolean("vibrate", on)' in hardware and 'keypad.vibrate = on' in hardware
assert 'phone.gameMode() ? this::soundSettings : this::menu' in method("audioProfile")
assert 'putBoolean("authenticSpeaker", i == 0)' in method("audioProfile")
assert 'getBoolean("authenticSpeaker", true)' in main
assert 'getBoolean("authenticSpeaker", true)' in phone
assert 'phone.gameMode() ? this::hardware : this::menu' in main
assert 'putString("filter", filters[i])' in method("display")
assert 'putString("turn", t[i])' in method("display")
assert 'putInt("cpu", CPU_SPEEDS[i])' in method("cpuClock")
assert 'phone.later("oc " + CPU_SPEEDS[i])' in method("cpuClock")
assert 'putInt("ram", RAM_SIZES[i])' in method("ramCapacity")
assert 'work("Restarting...", true' in method("ramCapacity")
assert '.toggle("Game Mode"' in method("modes") and 'modes(); mode();' in method("modes")
assert '.toggle("Diagnostic logging"' in method("debugLog")
assert 'putBoolean("debug", on)' in method("debugLog")
assert 'this::copyLog' in method("debugLog") and 'this::clearLog' in method("debugLog")
print("Game Mode settings source checks PASS")
