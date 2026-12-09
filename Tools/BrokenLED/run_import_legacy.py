# Commandlet wrapper: the Interchange FBX path syncs the Content Browser (needs Slate) and
# crashes under -run=pythonscript. Force the legacy FBX importer, then run import_and_wire.py.
import unreal, os
for cv in ("Interchange.FeatureFlags.Import.FBX 0", "Interchange.FeatureFlags.Import.FBX.ToLevel 0"):
    unreal.SystemLibrary.execute_console_command(None, cv)
here = os.path.dirname(os.path.abspath(__file__))
exec(open(os.path.join(here, "import_and_wire.py"), encoding="utf-8").read(), {"__name__": "__main__"})
