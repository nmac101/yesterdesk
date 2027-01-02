#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build target and renderer selection for the public host commands."""
import os
import platform
import sys

TARGETS = ('auto', 'linux-x64')
GPUS = ('auto', 'opengl', 'none')


def add_arguments(parser):
    parser.add_argument('--target', choices=TARGETS, default='auto',
                        help='build/run: host target; auto uses this machine; cross compilation is unavailable')
    parser.add_argument('--gpu', choices=GPUS, default='auto',
                        help='build/run: OpenGL, or none, which leaves hardware 3D out; CLI uses none')


def resolve(target='auto', gpu='auto', *, cli=False):
    machine = platform.machine().lower()
    local = 'linux-x64' if machine in ('x86_64', 'amd64') else None
    if target not in TARGETS or gpu not in GPUS:
        raise RuntimeError('Unknown host target or GPU backend')
    if local is None:
        raise RuntimeError('The host requires Linux x86_64')
    if target != 'auto' and target != local:
        raise RuntimeError(f'--target {target} cannot build on {sys.platform} {machine}; cross compilation is unavailable')
    if cli:
        if gpu not in ('auto', 'none'):
            raise RuntimeError('The CLI build has no GPU backend; use --gpu none or omit --gpu')
        return local, 'none'
    if gpu == 'auto':   # as host_gpu.h reads it
        gpu = 'none' if os.environ.get('NEO98_GPU') == 'none' else 'opengl'
    return local, gpu


def configure(target='auto', gpu='auto', *, cli=False):
    target, gpu = resolve(target, gpu, cli=cli)
    os.environ['NEO98_GPU'] = gpu
    os.environ['NEO98_WITH_OPENGL'] = '1' if gpu == 'opengl' else '0'
    return target, gpu
