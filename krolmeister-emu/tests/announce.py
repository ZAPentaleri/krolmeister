# Part of the Krolmeister Project (2019-2026).

"""Says aloud that a test on the emulator's screen is starting or has ended.

    python announce.py start "New game, then the arrival clips"
    python announce.py end "Finished. Nothing looked wrong"
    python announce.py voices

For tests that can be watched as they run (the app driven on the emulator), so
that whoever is at the computer can turn to the screen in time. Four notes come
first, rising for a start and falling for an end, then a short pause, then a
computer voice reads the text: about a second and a half to tune in. Uses the speech
that comes with Windows; where there is none it only prints the text.
"""

import subprocess
import sys

# Picks an English voice if one is installed (the system's own may be in another
# language), plays the tone, then speaks. The text arrives on standard input so
# that nothing in it is read as a command.
_SCRIPT = r"""
Add-Type -AssemblyName System.Speech
$voice = New-Object System.Speech.Synthesis.SpeechSynthesizer
$english = $voice.GetInstalledVoices() | Where-Object { $_.Enabled -and $_.VoiceInfo.Culture.Name -like 'en*' } | Select-Object -First 1
if ($english) { $voice.SelectVoice($english.VoiceInfo.Name) }
if ($args[0] -eq 'voices') {
    $voice.GetInstalledVoices() | ForEach-Object { $_.VoiceInfo.Name + '  ' + $_.VoiceInfo.Culture.Name }
    exit 0
}
if ($args[0] -eq 'start') { $notes = 523, 659, 784, 1047 } else { $notes = 1047, 784, 659, 523 }
foreach ($note in $notes) { [console]::Beep($note, 220) }
Start-Sleep -Milliseconds 500
$voice.Rate = 1
$voice.Speak([Console]::In.ReadToEnd())
"""


def announce(kind, text=""):
    """kind: "start", "end" or "voices". Returns True if the computer could speak."""
    if kind == "start":
        text = "Emulator test starting. " + text
    elif kind == "end":
        text = "Emulator test ended. " + text
    print(text)
    try:
        result = subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", _SCRIPT.replace("$args[0]", "'%s'" % kind)],
                                input=text, capture_output=True, text=True, timeout=60)
    except (OSError, subprocess.TimeoutExpired):
        return False
    if kind == "voices":
        print(result.stdout.strip())
    return result.returncode == 0


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1] not in ("start", "end", "voices"):
        sys.exit(__doc__)
    sys.exit(0 if announce(sys.argv[1], " ".join(sys.argv[2:])) else 1)
