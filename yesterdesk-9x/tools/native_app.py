#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Build the Windows runtime, the desktop host and the runners of the tests."""
from contextlib import contextmanager
import hashlib
import json
import os
import platform
import shutil
from pathlib import Path
import re
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98

sources = ['x86_vga', 'x86_state_resume', 'x86_screen_lock', 'glide_context', 'x86_glide', 'metal_context', 'redline_context', 'x86_card_apis', 'x86_ati3dcif', 'x86_sgl', 'x86_desktop', 'x86_screen_saver', 'x86_winhelp', 'x86_host_open', 'win16_config_manager', 'win16_common_controls', 'win16_property_sheet', 'x86_dinput_vxd', 'x86_dsound_vxd', 'x86_drwatson', 'x86_ndphlpr', 'x86_shrinker_vxd', 'x86_device_change', 'x86_inet16', 'x86_tsp3216s', 'x86_crypto_provider', 'x86_wsock2', 'win16_toolhelp', 'x86_mscdex', 'cd_audio', 'win16_mmthread', 'win16_mmio', 'win16_mmsystem', 'win16_gdi_entries', 'win16_driver', 'win16_capture', 'x86_thunk_hosted', 'x86_mm_driver', 'x86_print_setup', 'x86_print_draw', 'x86_print_shapes', 'x86_print_bitmaps', 'x86_print_document', 'config_manager', 'x86_kernel_lpt', 'x86_print_spool', 'win16_print', 'gdi_truetype', 'truetype_machine', 'opengl_context', 'x86_opengl', 'x86_print_driver', 'x86_win16_hosted', 'x86_user32_gates', 'x86_gdi32_gates', 'x86_comdlg32_completion', 'x86_win_event', 'x86_registry_hives', 'x86_mmio', 'x86_winmm_completion', 'x86_gdi32_completion', 'x86_user32_completion', 'dos_vm_truetype', 'x86_static_control', 'x86_pif_pages', 'x86_pif_options', 'x86_ddhal', 'x86_pifmgr', 'x86_mixer', 'dos_vm', 'dos_voodoo', 'x86_dos_vm', 'x86_census_imports', 'x86_scroll_dc', 'x86_mci', 'sound_synth', 'x86_midi_out', 'x86_dmusic16', 'win16_sound', 'win16_commdlg', 'x86_session_arena', 'x86_interrupts', 'sound_mixer', 'sound_microphone', 'pc_speaker', 'x86_wave_out', 'x86_wave_in', 'ne_loader', 'win16_dos', 'win16_user', 'win16_metafile', 'win16_shell', 'x86_module_image', 'x86_ddraw_driver', 'x86_mm_timer', 'x86_mm_devices', 'x86_advapi_registry', 'x86_advapi_crypto', 'x86_mdi', 'x86_gdi_fonts', 'x86_gdi_device', 'x86_gdi_paths', 'x86_gdi_metafile', 'x86_user_arrange', 'x86_window_exports', 'x86_window_icon', 'x86_window_info', 'x86_dlgdir', 'x86_user_draw_state', 'x86_user_session', 'x86_gdi_imports', 'x86_accelerators', 'x86_keyboard_translate', 'x86_user_regions', 'x86_dde_params', 'x86_user32_imports', 'x86_cursor', 'x86_animation', 'x86_frame_track', 'x86_kernel_ordinals_b', 'x86_kernel_pipes', 'x86_kernel_ordinals_a', 'x86_dde', 'x86_change_notification', 'x86_process_dword', 'x86_local_handles', 'x86_flat_thunk', 'x86_version16', 'x86_ddraw16', 'x86_dciman16', 'x86_dskapi16', 'x86_tooltip', 'x86_updown', 'x86_property_sheet', 'x86_tab', 'x86_message_box', 'x86_crt_output', 'x86_coordinates', 'x86_monitors', 'x86_multiwait', 'x86_font_create', 'x86_caret', 'x86_edit_menu', 'x86_font_charset', 'x86_font_width', 'x86_font_query', 'x86_shell_search', 'x86_shell_path_syntax', 'x86_keyboard_layout', 'x86_profile', 'profile_files', 'x86_menu_tracking', 'x86_common_init', 'x86_shell_registry', 'x86_shell_icons', 'x86_environment', 'x86_pointer_probe', 'x86_clipboard', 'x86_thread_control', 'x86_time', 'x86_kernel_paths', 'x86_thread_crt', 'x86_properties', 'x86_mapping', 'x86_kernel_objects', 'x86_semaphore', 'win98_crt_args', 'x86_args', 'win98_crt_locale', 'x86_locale', 'x86_hooks', 'virtual_memory', 'x86_memory', 'x86_mutex', 'x86_resources', 'x86_datafile', 'x86_critical', 'x86_activation', 'x86_atoms', 'x86_windows', 'x86_shell', 'x86_listbox', 'x86_combobox', 'x86_window_text', 'x86_user', 'win98_parameters', 'x86_gdi', 'x86_modules', 'win98_nls', 'x86_nls', 'win98_find', 'x86_find', 'x86_heap', 'win98_kernel', 'files', 'system_tree', 'volume', 'x86_files', 'win98_paths', 'win98_printf', 'x86_timers', 'win98_strings', 'x86_position', 'registry', 'registry_persist', 'x86_registry', 'x86_status', 'x86_list', 'win98_tree', 'tree_model', 'x86_tree', 'win_image', 'x86_image', 'win98_arrays', 'x86_common', 'win98_crt', 'fiber', 'win98_dialog', 'dialog_template', 'x86_dialog', 'x86_static_tls', 'x86_threads', 'x86_format', 'x86_crt', 'gdi_font_catalog', 'x86_font_catalog', 'x86_cpu_dual', 'x86_address_space', 'x86_app', 'crash_report', 'crash_collect', 'win98_exports', 'pe32', 'user', 'user_draw', 'gdi', 'dib_text', 'dibeng', 'win98_rect', 'text_edit', 'x86_cpu']

# A case of an API switch that does not return must say break; falling into the
# next API's handler would be silent otherwise.
FLAGS = ['-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-Werror=implicit-fallthrough']


def export_contract_assets():
    """Public builds use the checked-in API contracts, without Windows media."""
    for name in ('export_contract', 'native_module_exports', 'kernel_unsupported'):
        if not (ROOT / 'src' / ('interface_' + name + '.h')).is_file():
            raise RuntimeError('Missing public API contract: ' + name)


_assets_locked = False


def comparison_assets():
    """Load optional fixtures for internal comparison runners."""
    import importlib
    if not (ROOT / 'tools/unicorn_assets.py').is_file():
        raise RuntimeError('Comparison fixtures are unavailable in the public release; use a runtime-content host')
    # The tests of a host suite run side by side, and the fixtures are files
    # of one folder: one writer at a time, or a tool reads a definition file
    # another test is just writing.
    global _assets_locked
    if _assets_locked:  # a generator that asks again from inside
        importlib.import_module('unicorn_assets').generate()
        return
    import fcntl
    (ROOT / 'build').mkdir(exist_ok=True)
    with open(ROOT / 'build/comparison-assets.lock', 'w') as lock:
        fcntl.flock(lock, fcntl.LOCK_EX)
        _assets_locked = True
        try:
            importlib.import_module('unicorn_assets').generate()
        finally:
            _assets_locked = False


def fiber_source():
    return ROOT / 'src/fiber_x86_64.S'


def runtime_sources():
    return sources


def dos_vm_objects(flags, cache):
    """The DOS machine: tools/host_dos_vm.cpp, the provider
    over the libretro API, which opens the DOSBox Pure core as a dynamic
    library, one image per session.
    The interactive host always links them; a headless runner asks for them
    with build_test(..., dos_vm=True). The core is built by
    tools/build_dosbox_pure.py and reused while its stamp matches."""
    from build_dosbox_pure import core_dylib, state_identity
    from native_build import compile_objects
    # The core is a dynamic library the provider opens once per session;
    # the provider knows where it lies.
    core = core_dylib()
    objects = compile_objects(ROOT, [ROOT / 'tools/host_dos_vm.cpp', ROOT / 'tools/host_soundfont.cpp'], [*flags, f'-DNEO98_DOSBOX_CORE="{core.relative_to(ROOT)}"', f'-DNEO98_DOS_CORE_ID="{state_identity()}"'],
                              neo98.tool_environment(), cache)
    return objects



def link_runner(flags, compile_flags, source, inputs, link_flags, temporary, env):
    """Compile tools/<source> and link it with the given inputs into temporary.

    Compiling and linking in two steps keeps the clang driver from running
    dsymutil: with -g and a source file on the link line it writes a dSYM
    bundle for every runner, costing about a gigabyte of memory and several
    cores per test, and the bundle was deleted right after the link anyway.
    """
    obj = Path(str(temporary) + '.o')
    try:
        subprocess.run(['clang++', *flags, *compile_flags, '-c', str(ROOT / 'tools' / source), '-o', str(obj)],
                       cwd=ROOT, env=env, check=True)
        subprocess.run(['clang++', *flags, str(obj), *map(str, (i for i in inputs if i is not None)), *link_flags, '-o', str(temporary)],
                       cwd=ROOT, env=env, check=True)
    finally:
        obj.unlink(missing_ok=True)


@contextmanager
def cached_runner(binary, flags, compile_flags, source, inputs, link_flags, env,
                  cache, sidecars=()):
    """Serialize links and reuse only a complete build of these exact inputs.

    The runner uses the object cache too: clang -MD tracks its transitive
    headers, compiler, build environment and revision defines, just as for src/.
    The commit record is written last, after the binary and all sidecars.
    """
    from native_build import build_environment, compile_objects, locked, _hash, _identity, _response_files
    runner, = compile_objects(ROOT, [ROOT / 'tools' / source],
                              [*flags, *compile_flags], env, cache)
    inputs = [Path(i) for i in inputs if i is not None]
    # Explicit file operands on the link line include runtime objects.
    files = [runner, *inputs, *[Path(i) for i in link_flags if Path(i).is_file()]]
    files += [Path(__file__), ROOT / 'tools/native_build.py']
    key = _identity({'flags': flags, 'compile_flags': compile_flags,
                     'link_flags': list(map(str, link_flags)), 'inputs': list(map(str, inputs)),
                     'environment': build_environment(env), 'response_files': _response_files([*flags, *map(str, link_flags)], ROOT),
                     'files': {str(p): _hash(p) for p in files if p.is_file()}})
    stamp = Path(str(binary) + '.link.json')
    with locked(Path(str(binary) + '.link.lock')):
        reuse = False
        try:
            record = json.loads(stamp.read_text())
            outputs = [binary, *[Path(str(binary) + suffix) for suffix in sidecars]]
            reuse = record['key'] == key and all(
                str(p) in record['outputs'] for p in outputs) and all(
                Path(p).is_file() and _hash(p) == digest
                for p, digest in record['outputs'].items())
        except (OSError, ValueError, KeyError, TypeError):
            pass
        if reuse:
            yield None
            return
        temporary = binary.parent / f'.{binary.name}.{os.getpid()}'
        try:
            subprocess.run(['clang++', *flags, str(runner), *map(str, inputs),
                            *map(str, link_flags), '-o', str(temporary)],
                           cwd=ROOT, env=env, check=True)
            yield temporary
            outputs = [binary, *[Path(str(binary) + suffix) for suffix in sidecars]]
            if all(p.is_file() for p in outputs):
                pending = Path(str(temporary) + '.link.json')
                pending.write_text(json.dumps({'key': key, 'outputs': {
                    str(p): _hash(p) for p in outputs}}, sort_keys=True) + '\n')
                os.replace(pending, stamp)
        finally:
            temporary.unlink(missing_ok=True)


def stamp_flags(flags):
    """Git revision and build flags for the crash report, defined for the tool source only.

    They are appended to the final compile of tools/<runner>.cpp, never to the
    shared runtime objects, so a new commit does not invalidate the object cache.

    """
    try:
        revision = subprocess.check_output(['git', 'rev-parse', '--short', 'HEAD'], cwd=ROOT,
                                           text=True, stderr=subprocess.DEVNULL).strip()
        if subprocess.check_output(['git', 'status', '--porcelain'], cwd=ROOT, text=True,
                                   stderr=subprocess.DEVNULL).strip():
            revision += '+local changes'
    except Exception:
        revision = 'unknown'
    return [f'-DNEO98_REVISION="{revision}"', '-DNEO98_BUILD_FLAGS="' + ' '.join(flags) + '"']


def cpu_objects(flags, cache):
    """The engine that runs x86 code on the processor itself."""
    from native_build import compile_objects
    return compile_objects(ROOT, [ROOT / 'tools/host_native_cpu.cpp', ROOT / 'tools/direct_bridge.S'], flags, neo98.tool_environment(), cache)


# The engines a test runs its checks on, and the names it takes on its command line.
ENGINE_NAMES = ('native',)


def test_engines():
    return ENGINE_NAMES


def engine_link_extra():
    """What a test that links its own runner against the runtime objects adds
    to its link line for the processor engine."""
    return [*cpu_objects(FLAGS, ROOT / 'build/native-app/object-cache'), '-ldl', '-pthread']


def runtime_objects(content=False):
    """Compile the shared runtime once; objects follow `sources`, fiber first.

    content: compiled as the hosts are (tools/runner_windows.py FLAGS), so
    the tables come from setup's drive C: when the runner starts
    (tools/runner_windows_data.h) instead of the headers of build/generated
    that only the import tools of the private repository make. A runner
    linked against these objects loads them before it starts a guest."""
    from native_build import compile_objects
    out = ROOT / 'build/native-app'
    out.mkdir(exist_ok=True)
    if content:
        import runner_windows
    return compile_objects(ROOT,
        [fiber_source(), *[ROOT / 'src' / f'{s}.cpp' for s in runtime_sources()]],
        [*FLAGS, *runner_windows.FLAGS] if content else FLAGS, neo98.tool_environment(),
        out / ('object-cache-content' if content else 'object-cache'))


def object_directory(content=False):
    """The runtime objects under the <source>.cpp.o names the guests link
    against; content as runtime_objects."""
    objects = runtime_objects(content)
    directory = ROOT / ('build/native-app/objects-content' if content else 'build/native-app/objects')
    directory.mkdir(parents=True, exist_ok=True)
    for name, artifact in zip([fiber_source().name + '.o'] + [f'{s}.cpp.o' for s in runtime_sources()], objects):
        link = directory / name
        if link.is_symlink() and os.readlink(link) == str(artifact):
            continue
        # Several tests at once ask for the directory: each link is replaced
        # in one step, so none of them sees a name missing.
        temporary = directory / f'.{name}.{os.getpid()}'
        temporary.unlink(missing_ok=True)
        temporary.symlink_to(artifact)
        os.replace(temporary, link)
    return directory


def build_test(source, name, *, prepare_assets=True, dos_vm=False, opengl=None):
    # Sources include generated headers. Materialise the cheap ones even when
    # the caller asked to skip the generators, otherwise the compile fails and
    # the caller silently keeps whatever runner was built last.
    from serialui_assets import generate as serialui_assets
    serialui_assets()
    export_contract_assets()
    neo98.marlett_assets()
    neo98.user_resource_assets()
    if prepare_assets:
        neo98.win98_assets();neo98.text_assets();neo98.user_assets();neo98.frame_control_assets()
        neo98.dialog_assets();neo98.registry_assets()
        comparison_assets()
        neo98.message_table_assets()
    out = ROOT / 'build/native-app'
    out.mkdir(exist_ok=True)
    binary = out / name
    env = neo98.tool_environment()
    objects = runtime_objects()
    extra = dos_vm_objects(FLAGS, out / 'object-cache') if dos_vm else []
    libraries = ['-ldl', '-pthread']
    # DOS probes use the same GPU selection as the desktop host. Without
    # this, NEO98_PROBE_GPU silently installs no backend.
    with_opengl = opengl if opengl is not None else dos_vm and os.environ.get('NEO98_WITH_OPENGL', '1') == '1'
    gpu_flags = ['-DNEO98_WITH_OPENGL'] if with_opengl else []
    if with_opengl:
        extra += renderer_objects()
        libraries += RENDERER_LIBS
    extra += cpu_objects(FLAGS, out / 'object-cache')
    # Two tests may want the same runner at the same time: link to a private
    # name and move it into place, so neither reads a half-written binary.
    temporary = out / f'.{name}.{os.getpid()}'
    link_runner(FLAGS, [*stamp_flags(FLAGS), *gpu_flags], source, [*objects, *extra], libraries, temporary, env)
    os.replace(temporary, binary)
    return binary


FAST_FLAGS = ['-std=c++17', '-O2', '-g', '-Werror=implicit-fallthrough']


def release_dependencies(objects, cache, binary):
    """Reject Windows fixture headers in the objects selected for this link."""
    from check_release_embedded import check_dependencies
    from native_build import SELECTED_ENTRIES
    dependencies = set()
    selected = {Path(obj).stem for obj in objects}
    matched = set()
    # Objects compiled in this process: exactly the entries of this build.
    unknown = set()
    for obj in objects:
        entries = SELECTED_ENTRIES.get(str(obj))
        if not entries:
            unknown.add(Path(obj).stem)
            continue
        for entry in entries:
            record = json.loads(Path(entry).read_text())
            matched.add(record['object_sha256'])
            dependencies.update(record['dependencies'])
    # Other objects: every cache entry that produced those bytes.
    if unknown:
        for entry in (cache / 'entries').glob('*.json'):
            record = json.loads(entry.read_text())
            if record['object_sha256'] in unknown:
                matched.add(record['object_sha256'])
                dependencies.update(record['dependencies'])
    if matched != selected:
        raise RuntimeError('Missing compiler dependency records for release objects')
    problems = check_dependencies(dependencies)
    if problems:
        raise RuntimeError('\n'.join(problems))
    Path(str(binary) + '.dependencies.json').write_text(json.dumps(sorted(dependencies), indent=2) + '\n')


def build_fast(source, name, *, compile_flags=(), link_flags=(), extra_inputs=(), replaced=None, content=False):
    """Link a headless runner against the optimised, non-sanitized runtime.

    Benchmarks (tools/bench_dispatch.py) use it; tests keep the sanitizer build.
    The objects are shared with build_host through object-cache-fast.
    replaced: {name of a source of src/: a changed copy of it}, as in build_host.
    content: read the tables of drive C: when it starts, as the desktop does.
    """
    replaced = replaced or {}
    product = source in ('neo98_linux.cpp', 'neo98_cli.cpp', 'neo98_headless.cpp')
    # The headless probe of the tests and the runner of the session's cursor
    # bounds are built as the hosts are too: they read the tables of drive C:
    # when they start (tools/probe_application.cpp, tools/linux_session.h), so
    # a public checkout builds them without the headers of build/generated.
    content = content or product or source in ('probe_application.cpp', 'test_cursor_bounds.cpp')
    fast_flags = [*FAST_FLAGS, *(['-DNEO98_RUNTIME_CONTENT'] if content else [])]
    os.environ['PATH'] = neo98.tool_environment()['PATH']
    if not content:
        neo98.win98_assets(); neo98.text_assets(); neo98.user_assets(); neo98.frame_control_assets()
        neo98.dialog_assets(); neo98.registry_assets(); neo98.message_table_assets()
        comparison_assets()
        from serialui_assets import generate as serialui_assets
        serialui_assets()
        neo98.marlett_assets(); neo98.user_resource_assets()
    from native_build import compile_objects
    export_contract_assets()
    out = ROOT / 'build/native-app'
    out.mkdir(exist_ok=True)
    env = neo98.tool_environment()
    objects = compile_objects(ROOT,
        [fiber_source(), *[ROOT / 'src' / f'{s}.cpp' for s in runtime_sources()
                           if not (content and s == 'registry') and f'{s}.cpp' not in replaced]],
        [*fast_flags], env, out / 'object-cache-fast')
    if replaced:
        objects += compile_objects(ROOT, list(replaced.values()), [*fast_flags, '-I', str(ROOT / 'src')],
                                   env, out / 'object-cache-fast')
    if content:
        objects += compile_objects(ROOT, [ROOT / 'src/registry.cpp'], [*fast_flags, '-DNEO98_NO_REGISTRY_IMAGE'], env, out / 'object-cache-fast')
    engine = cpu_objects(fast_flags, out / 'object-cache-fast')
    binary = out / name
    if product:
        release_dependencies(objects, out / 'object-cache-fast', binary)
    with cached_runner(binary, fast_flags, [*stamp_flags(fast_flags), *compile_flags],
                       source, [*engine, *extra_inputs],
                       ['-ldl', '-pthread', *map(str, objects), *link_flags], env,
                       out / 'object-cache-fast', ('.objects.json',)) as temporary:
        if temporary is None:
            return binary
        records = []
        linked = {str(obj) for obj in objects}
        for entry in (out / 'object-cache-fast/entries').glob('*.json'):
            record = json.loads(entry.read_text())
            obj = out / 'object-cache-fast/objects' / (record['object_sha256'] + '.o')
            if str(obj) in linked: records.append({'source': record['source'], 'object': str(obj)})
        manifest = Path(str(temporary) + '.objects.json')
        manifest.write_text(json.dumps(records))
        try:
            os.replace(temporary, binary)
            os.replace(manifest, Path(str(binary) + '.objects.json'))
        finally:
            temporary.unlink(missing_ok=True); manifest.unlink(missing_ok=True)
    return binary


def build_host(name='neo98-host', replaced=None, *, opengl=None):
    """Build the desktop host, tools/neo98_linux.cpp, optimised.

    replaced: {name of a source of src/: a changed copy of it}, for a host
    that differs from the usual one the way a later one would.
    """
    from build_host_devices import build as build_hardware_manager
    build_hardware_manager()
    cflags = subprocess.check_output(['sdl2-config', '--cflags'], text=True).split()
    libs = subprocess.check_output(['sdl2-config', '--libs'], text=True).split()
    gtk_flags, gtk_libs = linux_gtk_flags()
    cflags += gtk_flags
    libs += gtk_libs
    extra = []
    # As the release package (tools/linux_app.py): OpenGL unless
    # NEO98_WITH_OPENGL=0, so every test that builds the host gets the
    # same one and none replaces it with a host without a rasterizer.
    with_opengl = opengl if opengl is not None else os.environ.get('NEO98_WITH_OPENGL', '1') == '1'
    if with_opengl:
        extra = renderer_objects()
        cflags += ['-DNEO98_WITH_OPENGL']
        libs += RENDERER_LIBS
    from native_build import compile_objects
    extra += compile_objects(ROOT, [ROOT / 'tools/host_devices/linux.cpp'], [*FAST_FLAGS, *gtk_flags],
                             neo98.tool_environment(), ROOT / 'build/native-app/object-cache-fast')
    extra += compile_objects(ROOT, [ROOT.parent / 'yesterdesk-shared/wm/engine.c'], ['-x', 'c', '-std=gnu11', '-O2', '-g'],
                             neo98.tool_environment(), ROOT / 'build/native-app/object-cache-fast')
    extra += dos_vm_objects(FAST_FLAGS, ROOT / 'build/native-app/object-cache-fast')
    cflags += ['-DNEO98_WITH_DOSBOX']
    return build_fast('neo98_linux.cpp', name, compile_flags=cflags, link_flags=['-lz', *libs], extra_inputs=extra,
                      replaced=replaced)


def build_headless_host(*, opengl=None):
    """neo98-headless, Windows without a window, which the tests drive
    (tools/neo98_headless.cpp). Not part of any package.

    opengl: as build_host, OpenGL unless NEO98_WITH_OPENGL=0."""
    if opengl is None:
        opengl = os.environ.get('NEO98_WITH_OPENGL', '1') == '1'
    from build_host_devices import build as build_hardware_manager
    from native_build import compile_objects
    build_hardware_manager()
    cflags = subprocess.check_output(['sdl2-config', '--cflags'], text=True).split()
    libs = subprocess.check_output(['sdl2-config', '--libs'], text=True).split()
    gtk_flags, _ = linux_gtk_flags()
    libs += ['-l:libgdk_pixbuf-2.0.so.0', '-lgio-2.0', '-lgobject-2.0', '-lglib-2.0']
    cache = ROOT / 'build/native-app/object-cache-fast'
    extra = compile_objects(ROOT, [ROOT / 'tools/host_devices/linux.cpp'], [*FAST_FLAGS, *gtk_flags], neo98.tool_environment(), cache)
    if opengl:
        extra += renderer_objects()
        cflags += ['-DNEO98_WITH_OPENGL']
        libs += [*RENDERER_LIBS, '-lX11']
    extra += dos_vm_objects(FAST_FLAGS, cache)
    cflags += ['-DNEO98_WITH_DOSBOX']
    return build_fast('neo98_headless.cpp', 'neo98-headless', compile_flags=cflags, link_flags=['-lz', *libs], extra_inputs=extra)


def linux_gtk_flags():
    """GTK is part of the GUI host; the CLI never links these libraries."""
    if subprocess.run(['pkg-config', '--exists', 'gtk+-3.0']).returncode == 0:
        return (subprocess.check_output(['pkg-config', '--cflags', 'gtk+-3.0'], text=True).split(),
                subprocess.check_output(['pkg-config', '--libs', 'gtk+-3.0'], text=True).split() + ['-lX11', '-lXext', '-lXrandr', '-lXcursor', '-lXfixes', '-lXi', '-lXss', '-lXcomposite', '-lXdamage', '-lXtst', '-lX11-xcb', '-lxcb', '-lm'])
    local = ROOT / 'build/toolchain/usr/include'
    if not (local / 'gtk-3.0/gtk/gtk.h').is_file():
        raise RuntimeError('GTK headers are missing. Install libgtk-3-dev to build the Linux GUI.')
    flags = ['-I' + str(local / name) for name in ('gtk-3.0', 'pango-1.0', 'atk-1.0', 'cairo',
             'gdk-pixbuf-2.0', 'harfbuzz', 'fribidi', 'freetype2', 'pixman-1')]
    flags += subprocess.check_output(['pkg-config', '--cflags', 'glib-2.0', 'gobject-2.0', 'gio-2.0'], text=True).split()
    return flags, ['-l:libgtk-3.so.0', '-l:libgdk-3.so.0', '-l:libgdk_pixbuf-2.0.so.0',
                   '-l:libcairo.so.2', '-lgio-2.0', '-lgobject-2.0', '-lglib-2.0', '-lX11', '-lXext', '-lXrandr', '-lXcursor', '-lXfixes', '-lXi', '-lXss', '-lXcomposite', '-lXdamage', '-lXtst', '-lX11-xcb', '-lxcb', '-lm']


# Mesa's driver calls the program's own drm functions (host_nouveau.h).
RENDERER_LIBS = ['-Wl,--export-dynamic-symbol=drm*']


def renderer_objects():
    """The renderer and the translator of Direct3D's shaders."""
    from native_build import compile_objects
    return compile_objects(ROOT, [ROOT / 'tools/host_opengl.cpp', ROOT / 'tools/host_nouveau.cpp', ROOT / 'tools/host_opengl_program.cpp',
                                 ROOT / 'src/d3d_shader_msl.cpp'], FAST_FLAGS,
                           neo98.tool_environment(), ROOT / 'build/native-app/object-cache-fast')


def build_probe(*, opengl=False):
    """Build the headless native runner used for Linux graphics and app tests."""
    if opengl:
        return build_fast('probe_application.cpp', 'neo98-probe-opengl',
                          compile_flags=['-DNEO98_WITH_OPENGL'], link_flags=RENDERER_LIBS,
                          extra_inputs=renderer_objects())
    return build_fast('probe_application.cpp', 'neo98-probe')


def test():
    out=ROOT/'build/native-app';report_path=out/'host-results.json'
    report_path.unlink(missing_ok=True)
    binary=build_test('test_native_app.cpp','test-native-app')
    exe = ROOT / 'build/programs/NOTEPAD.EXE'
    original = hashlib.sha256(exe.read_bytes()).hexdigest()
    # The FNT comes from the same local source as the guest's embedded copy.
    result = subprocess.run([str(binary), str(exe), str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
                             str(out / 'notepad.ppm')], capture_output=True, text=True)
    print(result.stdout, end='')
    print(result.stderr, end='', file=sys.stderr)
    result.check_returncode()
    assert hashlib.sha256(exe.read_bytes()).hexdigest() == original
    counters = re.search(r'NATIVE APP PASS.* calls=(\d+) callbacks=(\d+)', result.stdout)
    assert counters
    report = {'exe_sha256': original, 'source_file_unchanged': True, 'sanitizers': ['address', 'undefined'],
              'api_calls': int(counters[1]), 'callbacks': int(counters[2]),
              'word_wrap_toggles': 10, 'original_unsaved_message_box': 'cancelled with Escape and document preserved', 'exit_code': 0, 'remaining_windows': 0, 'remaining_gdi_objects': 0}
    report_path.write_text(json.dumps(report, indent=2) + '\n')
    return report


if __name__ == '__main__':
    test()
    # Guest runners using --objects must see the same class layouts as this build.
    object_directory()
