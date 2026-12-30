# loads the library whose path it is given, the way any python program would
import ctypes, os, sys, threading

lib = ctypes.CDLL(os.path.abspath(sys.argv[1]))
i64 = ctypes.c_int64


class Point(ctypes.Structure):
    _fields_ = [("x", ctypes.c_double), ("y", ctypes.c_double)]


def give(name, result, *args):
    f = getattr(lib, name)
    f.restype, f.argtypes = result, args
    return f


add = give("seal_add", i64, i64, i64)
text = give("seal_text", i64, i64, ctypes.c_char_p, i64)
divide = give("seal_divide", i64, i64, i64)
callback = ctypes.CFUNCTYPE(ctypes.c_int32, ctypes.c_int32)
each = give("seal_each", ctypes.c_int32, ctypes.c_int32, callback)

assert add(2, 3) == 5 and give("seal_calls", i64)() == 1
assert give("seal_far", ctypes.c_double, Point)(Point(3, 4)) == 5
moved = give("seal_move", Point, Point, ctypes.c_float)(Point(1, 2), 0.5)
assert (moved.x, moved.y) == (1.5, 2)
assert each(5, callback(lambda x: x * x)) == 30


def work():
    room = ctypes.create_string_buffer(64)
    for _ in range(100):
        assert text(3, room, 64) == 20 and room.value == b"READY0,READY1,READY2"
        done.append(1)


# threads of python, which nili has never seen, start and end while they use it
done = []
for _ in range(5):
    threads = [threading.Thread(target=work) for _ in range(6)]
    [t.start() for t in threads]
    [t.join() for t in threads]
assert len(done) == 3000

# a panic ends the program, like in one of nili's own
if len(sys.argv) > 2:
    divide(1, 0)
print("python uses it")
