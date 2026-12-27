# Shared runner for the later prop batches: reuses the helpers in make_props.py without changing it.
import os

HERE = os.path.dirname(os.path.abspath(__file__))
_src = open(os.path.join(HERE, "make_props.py"), encoding="utf-8").read().rstrip()
assert _src.endswith("main()")
lib = {"__name__": "props_lib", "__file__": os.path.join(HERE, "make_props.py")}
exec(compile(_src[:-len("main()")], "make_props.py", "exec"), lib)


def run(batch, props):
    lib["PROPS"] = props
    lib["FBX"] = os.path.join(HERE, "fbx", batch)
    lib["PREVIEW"] = os.path.join(HERE, "preview", batch)
    lib["main"]()
