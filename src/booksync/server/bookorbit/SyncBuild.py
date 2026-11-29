"""Build-only sync cohort and physical compiler evidence; no runtime entry."""
Import('env', 'phase')

if phase == 'compile':
    # The private adapter's many bounded codecs share validation and storage
    # helpers. Optimize that graph together without changing native reader or
    # SDK compilation; the ELF guard still requires the complete provider.
    c3_flags = ['-msave-restore'] if env.BoardConfig().get('build.mcu') == 'esp32c3' else []
    sync_flags = ['-flto'] + c3_flags
    def adapter_lto(target, source, env, for_signature):
        path = '/' + str(source[0]).replace('\\', '/') if source else ''
        stores = ('FilePublish.cpp', 'Identity.cpp', 'SourceAuthority.cpp', 'SourceFile.cpp',
                  'PositionStore.cpp', 'LifecycleJournal.cpp', 'PageJournal.cpp')
        # F25's separately budgeted Cover entry stays outside the sync cohort.
        private = ('/src/booksync/server/bookorbit/' in path and path.endswith('.cpp')
                   and not path.endswith('/Cover.cpp'))
        storage = any(path.endswith('/src/booksync/storage/' + name) for name in stores)
        native = any(path.endswith(name) for name in (
            '/src/NativeBookmarkFile.cpp', '/src/NativeClippingFile.cpp',
            '/src/booksync/reader/IdentityClaim.cpp', '/src/booksync/reader/IdentityArchive.cpp',
            '/lib/KOReaderSync/ChapterTextAnchor.cpp'))
        if private or storage or native:
            return sync_flags
        # Share register-save prologues across BookSync on C3. Ordinary objects
        # retain their existing stack gates; reader and SDK objects are outside
        # this source boundary, and S3 never receives this RISC-V option.
        return c3_flags if '/src/booksync/' in path and path.endswith('.cpp') else []
    # A SCons flag generator composes with the existing stack-frame middleware;
    # a second Object middleware would try to compile an already-built object.
    env.Append(CCFLAGS=[adapter_lto])
elif phase == 'link':
    # LTO emits frames during the final compiler pass, not initial bytecode
    # compilation. CI measures these final frames against the existing native
    # 512-byte gate; unrelated SDK HTTP buffers retain their own frame policy.
    # Stable build-local LTO objects keep maps attributable without accepting
    # arbitrary absolute temporary paths in the size report.
    flags = ['-flto', '-fstack-usage', '-save-temps=obj']
    if env.BoardConfig().get('build.mcu') == 'esp32c3':
        flags.append('-msave-restore')
    env.Append(LINKFLAGS=flags)
else:
    raise ValueError('unknown sync build phase')
