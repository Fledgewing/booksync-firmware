"""Optional numeric-only refresh ledgers, applied to application and HAL TUs."""
import os

Import('env')  # noqa: F821 - provided by SCons
value = os.environ.get('BOOKSYNC_REFRESH_PROFILE', '0')
if value not in ('0', '1'):
    raise ValueError('BOOKSYNC_REFRESH_PROFILE must be 0 or 1')
if value == '1':
    env.Append(CPPDEFINES=[('BOOKSYNC_REFRESH_PROFILE', 1)])  # noqa: F821 - provided by SCons
