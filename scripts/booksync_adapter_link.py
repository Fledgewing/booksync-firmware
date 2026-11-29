"""Replay declared sync build bridges after platform linker defaults."""
Import('env')
for hook in env.get('BOOKSYNC_SYNC_BUILD_HOOKS', []):
    env.SConscript(hook, exports={'env': env, 'phase': 'link'})
