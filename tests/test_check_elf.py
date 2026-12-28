"""scripts/check_elf.py: calls that could take the controller from the system are refused by name."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent / "scripts"))
from check_elf import unlisted_calls


def test_listed_calls_pass():
    assert unlisted_calls(b"\0scePadOpen\0sceAudioOutOutput\0sceVideoOutOpen\0") == []


def test_calls_that_take_the_controller_are_refused():
    names = ["sceBluetoothHidDisconnectDevice", "sceMbusDisconnectDevice", "scePadVirtualDeviceAddDevice", "sceHidControlInit"]
    assert unlisted_calls("\0".join(["", *names, ""]).encode()) == sorted(names)
