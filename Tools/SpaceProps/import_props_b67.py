# Unreal editor script: import batches 6 and 7 (all but BodyBag). Same steps as import_props_fit.py.
# UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file>
import os, re

HERE = os.path.dirname(os.path.abspath(__file__))
PROPS = {"b6": ["CrewChair", "CommandChair", "CrewDesk", "MessTable", "LoungeSofa", "Footlocker",
                "EmergencyCabinet", "OpsConsole", "Stool", "Gurney", "IVStand"],
         "b7": ["HealthInjector", "AudioLog", "HackingTool", "MotionScanner", "RepairKit", "RationPack",
                "CrewMug", "PipeWrench", "Crowbar", "SaveBeacon", "UpgradeBench", "VentGrate"]}

src = open(os.path.join(HERE, "import_props_fit.py"), encoding="utf-8").read()
src, n = re.subn(r"PROPS = \{.*?\}\n", lambda m: "PROPS = %r\n" % PROPS, src, count=1, flags=re.S)
assert n == 1
exec(compile(src, "import_props_fit.py", "exec"), {"__name__": "__main__", "__file__": os.path.join(HERE, "import_props_fit.py")})
