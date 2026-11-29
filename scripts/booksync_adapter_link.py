"""Link the private adapter LTO graph after the platform's default -fno-lto."""
Import('env')
# Only the adapter sources carry LTO bytecode. Native reader and SDK objects
# retain their existing compilation; the final driver must enable its plugin.
if 'simulator' not in env['PIOENV']:
    # LTO emits frames during the final compiler pass, not initial bytecode
    # compilation. CI measures these final frames against the existing native
    # 512-byte gate; unrelated SDK HTTP buffers retain their own frame policy.
    flags = ['-flto', '-fstack-usage']
    if env.BoardConfig().get('build.mcu') == 'esp32c3':
        flags.append('-msave-restore')
    env.Append(LINKFLAGS=flags)
