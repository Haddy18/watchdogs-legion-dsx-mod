"""Read a DualSense or DualShock 4 straight from the Windows HID stack.

No dependency: SetupAPI + hid.dll + kernel32 through ctypes.

The game keeps its own input path; this module only gives the mod the buttons
and the analog triggers so it can pick the right effects.
"""

import ctypes
import threading
import time
from ctypes import wintypes as w

setupapi = ctypes.WinDLL("setupapi", use_last_error=True)
hid = ctypes.WinDLL("hid", use_last_error=True)
kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)


class GUID(ctypes.Structure):
    _fields_ = [("Data1", w.DWORD), ("Data2", w.WORD), ("Data3", w.WORD),
                ("Data4", ctypes.c_ubyte * 8)]


class SP_DEVICE_INTERFACE_DATA(ctypes.Structure):
    _fields_ = [("cbSize", w.DWORD), ("InterfaceClassGuid", GUID),
                ("Flags", w.DWORD), ("Reserved", ctypes.c_void_p)]


class HIDD_ATTRIBUTES(ctypes.Structure):
    _fields_ = [("Size", w.ULONG), ("VendorID", w.USHORT),
                ("ProductID", w.USHORT), ("VersionNumber", w.USHORT)]


GUID_HID = GUID(0x4D1E55B2, 0xF16F, 0x11CF,
                (ctypes.c_ubyte * 8)(0x88, 0xCB, 0x00, 0x11, 0x11, 0x00, 0x00, 0x30))
DIGCF_PRESENT = 0x2
DIGCF_DEVICEINTERFACE = 0x10
GENERIC_READ = 0x80000000
FILE_SHARE_READ_WRITE = 0x3
OPEN_EXISTING = 3
INVALID_HANDLE = ctypes.c_void_p(-1).value

setupapi.SetupDiGetClassDevsW.restype = ctypes.c_void_p
setupapi.SetupDiGetClassDevsW.argtypes = [ctypes.POINTER(GUID), w.LPCWSTR, w.HWND, w.DWORD]
setupapi.SetupDiEnumDeviceInterfaces.restype = w.BOOL
setupapi.SetupDiEnumDeviceInterfaces.argtypes = [ctypes.c_void_p, ctypes.c_void_p,
                                                ctypes.POINTER(GUID), w.DWORD,
                                                ctypes.POINTER(SP_DEVICE_INTERFACE_DATA)]
setupapi.SetupDiGetDeviceInterfaceDetailW.restype = w.BOOL
setupapi.SetupDiGetDeviceInterfaceDetailW.argtypes = [
    ctypes.c_void_p, ctypes.POINTER(SP_DEVICE_INTERFACE_DATA), ctypes.c_void_p,
    w.DWORD, ctypes.POINTER(w.DWORD), ctypes.c_void_p]
setupapi.SetupDiDestroyDeviceInfoList.argtypes = [ctypes.c_void_p]
kernel32.CreateFileW.restype = ctypes.c_void_p
kernel32.CreateFileW.argtypes = [w.LPCWSTR, w.DWORD, w.DWORD, ctypes.c_void_p,
                                 w.DWORD, w.DWORD, ctypes.c_void_p]
kernel32.ReadFile.argtypes = [ctypes.c_void_p, ctypes.c_void_p, w.DWORD,
                              ctypes.POINTER(w.DWORD), ctypes.c_void_p]
kernel32.CloseHandle.argtypes = [ctypes.c_void_p]
hid.HidD_GetAttributes.argtypes = [ctypes.c_void_p, ctypes.POINTER(HIDD_ATTRIBUTES)]

SONY = 0x054C
DUALSENSE_PIDS = {0x0CE6, 0x0DF2}
DUALSENSE_EDGE_PIDS = {0x0DF2}
DS4_PIDS = {0x05C4, 0x09CC, 0x05C5}


# --- buttons -------------------------------------------------------------

def _bits(value):
    return {i for i in range(8) if value >> i & 1}


def _parse_common(btn0, btn1, btn2, ds5):
    buttons = set()
    if btn0 & 0x10:
        buttons.add("square" if not ds5 else "square")
    if btn0 & 0x20:
        buttons.add("cross")
    if btn0 & 0x40:
        buttons.add("circle")
    if btn0 & 0x80:
        buttons.add("triangle")
    if btn1 & 0x01:
        buttons.add("l1")
    if btn1 & 0x02:
        buttons.add("r1")
    if btn1 & 0x04:
        buttons.add("l2")
    if btn1 & 0x08:
        buttons.add("r2")
    if btn1 & 0x10:
        buttons.add("share")
    if btn1 & 0x20:
        buttons.add("options")
    if btn1 & 0x40:
        buttons.add("l3")
    if btn1 & 0x80:
        buttons.add("r3")
    if btn2 & 0x01:
        buttons.add("ps")
    if btn2 & 0x02:
        buttons.add("touchpad")
    if ds5 and btn2 & 0x04:
        buttons.add("mute")
    return buttons


class PadState:
    """Latest known state of one controller."""

    __slots__ = ("l2", "r2", "lx", "ly", "rx", "ry", "buttons", "stamp", "connected")

    def __init__(self):
        self.l2 = 0
        self.r2 = 0
        self.lx = 128
        self.ly = 128
        self.rx = 128
        self.ry = 128
        self.buttons = set()
        self.stamp = 0.0
        self.connected = False

    @property
    def aim(self):
        return self.l2 > 30

    @property
    def fire(self):
        return self.r2 > 30


def _decode(buf, size, ds5, product_id):
    """Return a PadState from one input report, or None."""
    if size < 10:
        return None
    report = buf[0]
    if ds5:
        if report == 0x01:       # USB
            base = 1
        elif report == 0x31:     # Bluetooth
            base = 2
        else:
            return None
        if size < base + 10:
            return None
        state = PadState()
        state.lx, state.ly, state.rx, state.ry = buf[base], buf[base + 1], buf[base + 2], buf[base + 3]
        state.l2, state.r2 = buf[base + 4], buf[base + 5]
        state.buttons = _parse_common(buf[base + 7], buf[base + 8], buf[base + 9], True)
    else:
        if report == 0x01:       # USB
            base = 1
        elif report == 0x11:     # Bluetooth
            base = 2
        else:
            return None
        if size < base + 9:
            return None
        state = PadState()
        state.lx, state.ly, state.rx, state.ry = buf[base], buf[base + 1], buf[base + 2], buf[base + 3]
        state.buttons = _parse_common(buf[base + 4], buf[base + 5], buf[base + 6], False)
        state.l2, state.r2 = buf[base + 7], buf[base + 8]
    state.connected = True
    state.stamp = time.monotonic()
    return state


def _device_paths():
    """Yield (path, vendor, product) for every present HID interface."""
    hdev = setupapi.SetupDiGetClassDevsW(ctypes.byref(GUID_HID), None, None,
                                         DIGCF_PRESENT | DIGCF_DEVICEINTERFACE)
    if not hdev:
        return
    try:
        index = 0
        while True:
            did = SP_DEVICE_INTERFACE_DATA()
            did.cbSize = ctypes.sizeof(did)
            if not setupapi.SetupDiEnumDeviceInterfaces(
                    ctypes.c_void_p(hdev), None, ctypes.byref(GUID_HID), index, ctypes.byref(did)):
                return
            index += 1
            p_did = ctypes.byref(did)
            size = w.DWORD(0)
            setupapi.SetupDiGetDeviceInterfaceDetailW(ctypes.c_void_p(hdev), p_did, None, 0,
                                                      ctypes.byref(size), None)
            if not size.value:
                continue
            buf = ctypes.create_string_buffer(size.value)
            ctypes.cast(buf, ctypes.POINTER(w.DWORD))[0] = 8
            if not setupapi.SetupDiGetDeviceInterfaceDetailW(ctypes.c_void_p(hdev), p_did, buf,
                                                             size, None, None):
                continue
            path = ctypes.wstring_at(ctypes.addressof(buf) + ctypes.sizeof(w.DWORD))
            handle = kernel32.CreateFileW(path, GENERIC_READ, FILE_SHARE_READ_WRITE,
                                          None, OPEN_EXISTING, 0, None)
            if handle == INVALID_HANDLE:
                continue
            attrs = HIDD_ATTRIBUTES()
            attrs.Size = ctypes.sizeof(attrs)
            hid.HidD_GetAttributes(handle, ctypes.byref(attrs))
            kernel32.CloseHandle(handle)
            yield path, attrs.VendorID, attrs.ProductID
    finally:
        setupapi.SetupDiDestroyDeviceInfoList(ctypes.c_void_p(hdev))


def find_pads():
    found = []
    for path, vendor, product in _device_paths():
        if vendor != SONY:
            continue
        if product in DUALSENSE_PIDS or product in DS4_PIDS:
            found.append((path, product))
    return found


class PadReader:
    """Keeps one PadState per controller, updated by a background thread."""

    def __init__(self, on_state=None):
        self.state = PadState()
        self.on_state = on_state
        self._threads = []
        self._stop = threading.Event()
        self._lock = threading.Lock()

    # --- thread per device ----------------------------------------------
    def _read_loop(self, path, product):
        handle = kernel32.CreateFileW(path, GENERIC_READ, FILE_SHARE_READ_WRITE,
                                      None, OPEN_EXISTING, 0, None)
        if handle == INVALID_HANDLE:
            return
        ds5 = product in DUALSENSE_PIDS
        buffer = ctypes.create_string_buffer(128)
        read = w.DWORD(0)
        try:
            while not self._stop.is_set():
                ok = kernel32.ReadFile(handle, buffer, 128, ctypes.byref(read), None)
                if not ok or not read.value:
                    break
                state = _decode(memoryview(buffer.raw[:read.value]), read.value, ds5, product)
                if state is None:
                    continue
                with self._lock:
                    self.state = state
                if self.on_state:
                    self.on_state(state)
                if self._stop.is_set():
                    break
        finally:
            kernel32.CloseHandle(handle)

    def start(self):
        self.scan()
        return self

    def scan(self):
        for path, product in find_pads():
            thread = threading.Thread(target=self._read_loop, args=(path, product), daemon=True)
            thread.start()
            self._threads.append(thread)

    def alive(self):
        return any(t.is_alive() for t in self._threads)

    def snapshot(self):
        with self._lock:
            state = PadState()
            state.l2 = self.state.l2
            state.r2 = self.state.r2
            state.lx, state.ly = self.state.lx, self.state.ly
            state.rx, state.ry = self.state.rx, self.state.ry
            state.buttons = set(self.state.buttons)
            state.stamp = self.state.stamp
            state.connected = self.state.connected
            return state

    def stop(self):
        self._stop.set()
