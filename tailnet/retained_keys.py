# SPDX-License-Identifier: GPL-3.0-or-later
"""Pinned build-only replacement of MicroLink's implicit identity generation."""
import hashlib

PINNED_KEYS_SHA = '2f734567a1c3b92273e23560fab0ebdc8698167b14515122b2e87a761dcb22c5'


def strict_identity_source(source):
    start = source.index('static void generate_keypair(')
    end = source.index('\n/* ============================================================================', start)
    if hashlib.sha256(source[start:end].encode()).hexdigest() != PINNED_KEYS_SHA:
        raise ValueError('Pinned identity loader changed; review strict reuse integration')
    if source.count('load_or_generate_keys(ml)') != 1:
        raise ValueError('Pinned identity call changed; review strict reuse integration')
    # Keep generation reachable only for an explicitly provisioned auth key.
    # Normal retained-reader boots still use the read-only loader below.
    provision = source[start:end].replace('load_or_generate_keys', 'booksync_provision_keys')
    failure_start = provision.index('    if (err != ESP_OK) {')
    failure_end = provision.index('\n    size_t key_len', failure_start)
    provision = provision[:failure_start] + '    if (err != ESP_OK) return err;\n' + provision[failure_end:]
    result = source[:start] + '#include "RetainedKeys.h"\n' + provision + source[end:]
    return result.replace('load_or_generate_keys(ml)',
                          '((ml->config.auth_key && ml->config.auth_key[0]) ? '
                          'booksync_provision_keys(ml) : booksync_load_retained_keys(ml))')
