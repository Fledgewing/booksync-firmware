"""Compile the real capability header for recovery copy approval and USB gating."""
from pathlib import Path
import os
import subprocess
import unittest

ROOT = Path(__file__).resolve().parents[3]

class RecoveryCapability(unittest.TestCase):
    def test_profile_matrix_requires_pro_and_usb(self):
        profiles = [
            ('SIMULATOR_DEVICE_X3', 0, 0),
            ('SIMULATOR_DEVICE_X4_CLASSIC', 1, 0),
            ('SIMULATOR_DEVICE_X4_PRO', 1, 1),
            ('SIMULATOR_DEVICE_X4_PRO', 0, 0),
            ('FREEINK_DEVICE_X3', 0, 0),
            ('FREEINK_DEVICE_X4CLASSIC', 1, 0),
            ('FREEINK_DEVICE_X4PRO', 1, 1),
            ('FREEINK_DEVICE_X4PRO', 0, 0),
        ]
        for device, usb, expected in profiles:
            with self.subTest(device=device, usb=usb):
                source = '#include "AppCapabilities.h"\nstatic_assert(CROSSINK_APP_CAP_SETTINGS_CODE_USB_RECOVERY == ' + str(expected) + ');\n'
                result = subprocess.run([os.environ.get('CXX', 'c++'), '-std=c++20', '-fsyntax-only', '-x', 'c++',
                                         '-DSIMULATOR', '-DCROSSINK_APP_CAP_TOUCH=0',
                                         '-DCROSSINK_APP_CAP_USB_DRIVE=' + str(usb), '-D' + device + '=1',
                                         '-I' + str(ROOT / 'include'), '-'], input=source, text=True, capture_output=True)
                self.assertEqual(result.returncode, 0, result.stderr)

if __name__ == '__main__':
    unittest.main()
