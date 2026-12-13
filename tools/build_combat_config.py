"""Build the Combat 5.0 configurator with native output and map view labels (Windows)."""
import argparse
import ctypes
import hashlib
from pathlib import Path
import shutil
import tempfile
from ctypes import wintypes

STOCK = '6a4ca918212298c1b54ef3681ddb52f392e86d82d80385de64af2831a70e326b'


def short_string(text):
    data = text.encode('ascii')
    return bytes([len(data)]) + data


def edit_form(form):
    def replace(old, new):
        nonlocal form
        if form.count(old) != 1:
            raise ValueError('Unexpected Combat configurator form')
        form = form.replace(old, new)

    for old, new in [('Resolution', 'Game view (visible map area)'),
                     ('Presentation', 'Display mode (game and lobby)')]:
        prop = short_string('Caption') + b'\x06'
        replace(prop + short_string(old), prop + short_string(new))

    def items(labels):
        return short_string('Items.Strings') + b'\x01' + b''.join(
            b'\x06' + short_string(label) for label in labels) + b'\x00'

    replace(items(['Fullscreen', 'Fullscreen Upscaled', 'Borderless', 'Windowed']),
            items(['Fullscreen (desktop resolution)', 'Fullscreen Upscaled (desktop resolution)',
                   'Borderless (desktop resolution)', 'Windowed (game and lobby)']))
    replace(b'\x06' + short_string('832x480    (16:9)'),
            b'\x06' + short_string('832x480    (16:9, default)'))
    return form


def build(source, destination):
    if hashlib.sha256(source.read_bytes()).hexdigest() != STOCK:
        raise ValueError('Expected the stock Combat 5.0 configurator')
    kernel = ctypes.WinDLL('kernel32', use_last_error=True)
    handle, word, size = wintypes.HANDLE, wintypes.WORD, wintypes.DWORD
    name, ptr = wintypes.LPCWSTR, ctypes.c_void_p

    def api(symbol, result, *args):
        fn = getattr(kernel, symbol)
        fn.restype, fn.argtypes = result, args
        def checked(*values):
            value = fn(*values)
            if not value:
                raise ctypes.WinError(ctypes.get_last_error())
            return value
        return checked

    module = api('LoadLibraryExW', handle, name, handle, size)(str(source.resolve()), None, 2)
    try:
        resource = api('FindResourceExW', handle, handle, ptr, name, word)(module, 10, 'TCONFIGFORM', 0)
        loaded = api('LoadResource', handle, handle, handle)(module, resource)
        data = api('LockResource', ptr, handle)(loaded)
        length = api('SizeofResource', size, handle, handle)(module, resource)
        form = edit_form(ctypes.string_at(data, length))
    finally:
        api('FreeLibrary', wintypes.BOOL, handle)(module)

    with tempfile.TemporaryDirectory(dir=destination.parent) as tmp:
        output = Path(tmp) / 'config.exe'
        shutil.copyfile(source, output)
        update = api('BeginUpdateResourceW', handle, name, wintypes.BOOL)(str(output), False)
        end = api('EndUpdateResourceW', wintypes.BOOL, handle, wintypes.BOOL)
        try:
            api('UpdateResourceW', wintypes.BOOL, handle, ptr, name, word, ptr, size)(
                update, 10, 'TCONFIGFORM', 0, form, len(form))
        except BaseException:
            end(update, True)
            raise
        end(update, False)
        output.replace(destination)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path)
    parser.add_argument('destination', type=Path)
    args = parser.parse_args()
    build(args.source, args.destination)
