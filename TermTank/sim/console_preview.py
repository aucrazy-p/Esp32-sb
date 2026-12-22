import base64
import ctypes
import hashlib
import re
import select
import struct

FRAME_BYTES = 240 * 240 * 2
PAYLOAD_BYTES = FRAME_BYTES + 2 * (240 * 240 // 32768 + 2)
METADATA_BYTES = 128
WEBSOCKET_GUID = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"


def configure_preview(lib):
    lib.sim_console_preview_subscribe.argtypes = [ctypes.c_char_p]
    lib.sim_console_preview_subscribe.restype = ctypes.c_int
    lib.sim_console_preview_authorized.argtypes = [ctypes.c_char_p]
    lib.sim_console_preview_authorized.restype = ctypes.c_bool
    lib.sim_console_preview_unsubscribe.argtypes = []
    lib.sim_console_preview_unsubscribe.restype = None
    lib.sim_console_preview_frame.argtypes = [ctypes.c_uint32, ctypes.c_void_p, ctypes.c_void_p,
                                              ctypes.POINTER(ctypes.c_size_t)]
    lib.sim_console_preview_frame.restype = ctypes.c_uint32
    lib.sim_console_preview_count.argtypes = []
    lib.sim_console_preview_count.restype = ctypes.c_uint32


def header_tokens(value):
    return [part.strip() for part in value.split(",")]


def accept_key(value):
    try:
        if len(base64.b64decode(value, validate=True)) == 16:
            return base64.b64encode(hashlib.sha1((value + WEBSOCKET_GUID).encode("ascii")).digest()).decode("ascii")
    except ValueError:
        pass
    return None


def send_frame(connection, opcode, payload):
    size = len(payload)
    if size < 126:
        header = struct.pack("!BB", 0x80 | opcode, size)
    elif size < 1 << 16:
        header = struct.pack("!BBH", 0x80 | opcode, 126, size)
    else:
        header = struct.pack("!BBQ", 0x80 | opcode, 127, size)
    connection.sendall(header)
    connection.sendall(payload)


def read_controls(connection, pending):
    chunk = connection.recv(256)
    if not chunk:
        return False
    pending.extend(chunk)
    while len(pending) >= 2:
        opcode, length = pending[:2]
        size = length & 0x7f
        if opcode not in (0x88, 0x89, 0x8a) or not length & 0x80 or size > 125 or (opcode == 0x88 and size == 1):
            send_frame(connection, 8, struct.pack("!H", 1002))
            return False
        if len(pending) < 6 + size:
            break
        if opcode != 0x8a:
            payload = bytes(pending[6 + index] ^ pending[2 + index % 4] for index in range(size))
            send_frame(connection, 8 if opcode == 0x88 else 10, payload)
        del pending[:6 + size]
        if opcode == 0x88:
            return False
    return True


def serve_preview(handler, lib):
    protocols = header_tokens(handler.headers.get("Sec-WebSocket-Protocol", ""))
    tokens = [value[7:].encode("ascii") for value in protocols if re.fullmatch(r"bearer\.[0-9a-f]{32}", value)]
    if "termtank" not in protocols or len(tokens) != 1 or not lib.sim_console_preview_authorized(tokens[0]):
        handler.send_error(401)
        return
    token = tokens[0]
    accept = accept_key(handler.headers.get("Sec-WebSocket-Key", ""))
    if (not accept or handler.headers.get("Sec-WebSocket-Version") != "13"
            or handler.headers.get("Upgrade", "").lower() != "websocket"
            or "upgrade" not in header_tokens(handler.headers.get("Connection", "").lower())
            or handler.headers.get("Content-Length", "0") != "0" or handler.headers.get("Transfer-Encoding")):
        handler.send_error(400)
        return

    status = lib.sim_console_preview_subscribe(token)
    if status != 200:
        handler.send_error(status)
        return
    try:
        handler.close_connection = True
        handler.send_response(101)
        handler.send_header("Connection", "Upgrade")
        handler.send_header("Upgrade", "websocket")
        handler.send_header("Sec-WebSocket-Accept", accept)
        handler.send_header("Sec-WebSocket-Protocol", "termtank")
        handler.end_headers()

        connection = handler.connection
        connection.settimeout(1)
        sequence = 0
        pending = bytearray()
        metadata = ctypes.create_string_buffer(METADATA_BYTES)
        payload = ctypes.create_string_buffer(PAYLOAD_BYTES)
        size = ctypes.c_size_t()
        while True:
            (readable, _, _) = select.select([connection], [], [], 0.05)
            if readable and not read_controls(connection, pending):
                break
            if not lib.sim_console_preview_authorized(token):
                send_frame(connection, 8, struct.pack("!H", 1008))
                break
            new_sequence = lib.sim_console_preview_frame(sequence, metadata, payload, ctypes.byref(size))
            if new_sequence:
                sequence = new_sequence
                send_frame(connection, 1, metadata.value)
                send_frame(connection, 2, memoryview(payload)[:size.value])
    except OSError:
        pass
    finally:
        lib.sim_console_preview_unsubscribe()
