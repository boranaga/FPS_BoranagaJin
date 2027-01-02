"""Create /Game/BORANAGA/Effect/Window/NS_WindowAirLeak from NS_GasJet_Base.

Run headless (editor closed):
  UnrealEditor-Cmd <uproject> -run=pythonscript -script=<this file> -AllowCommandletRendering -unattended

NS_GasJet_Base already has the needed stack (SpawnRate 240/s, two Custom HLSL scratch modules, User.JetSpeed /
JetLength / JetHalfAngle / HoleRadius). This script duplicates it, replaces the HLSL of both scratch modules and
makes the sprites velocity aligned. Saving the system compiles it (UNiagaraSystem::PreSave waits for the compile).

UNiagaraNodeCustomHlsl::CustomHlsl is private and not reachable through set_editor_property, so it is written
with the 'set <object path> CustomHlsl <text>' console command. That command takes the rest of the line verbatim,
so the HLSL is sent as one line with /* */ comments.
"""
import unreal

SRC = '/Game/BORANAGA/Effect/Gas/NS_GasJet_Base'
DST = '/Game/BORANAGA/Effect/Window/NS_WindowAirLeak'

SPAWN_HLSL = r"""
// Window air leak spawn. Inputs: JetSpeed, JetLength, JetHalfAngle, HoleRadius, R0..R3 (uniform [0,1]).
// Outputs: SpawnPosition (float3), SpawnVelocity (float3), Lifetime (float).
// Local space: the hole is the YZ disc at the origin, +X points to space, -X is the room.
// Each particle flies a straight line that starts in the room, crosses the hole disc and leaves toward space,
// so streaks converge into the hole and fan out behind it. It crosses the hole at 40% of its life.
float a = radians(clamp(JetHalfAngle, 1.0, 80.0));
float ct = lerp(cos(a), 1.0, saturate(R0));
float st = sqrt(max(0.0, 1.0 - ct * ct));
float phi = 6.28318530718 * R1;
float3 Dir = float3(ct, st * cos(phi), st * sin(phi));
float r = max(0.0, HoleRadius) * 0.8 * sqrt(saturate(R2));
float psi = 6.28318530718 * R3;
float3 Cross = float3(0.0, r * cos(psi), r * sin(psi));
float L = clamp(JetLength, 1.0, 150.0);
float InDist = L * lerp(0.3, 1.0, saturate(R0));
float Speed = max(1.0, JetSpeed);
SpawnPosition = Cross - Dir * InDist;
SpawnVelocity = Dir * Speed;
Lifetime = max(0.001, 2.5 * InDist / Speed);
"""

UPDATE_HLSL = r"""
// Window air leak look. Inputs: NormalizedAge, HoleRadius, JetLength, JetHalfAngle (float).
// Outputs: GasColor (float4), SpriteSize (float2). Sprites are velocity aligned: SpriteSize.y is the streak length.
// Age 0..0.4: room air rushing toward the hole (thin streaks, faint -> bright). The player sees this side.
// Age 0.4..1: expanding, freezing plume outside the hole (wider, fading).
// CPU VM compatible: arithmetic only, no branches.
float t = saturate(NormalizedAge);
float L = clamp(JetLength, 1.0, 150.0);
float R = max(0.5, HoleRadius);
float inT = saturate(t / 0.4);
float outT = saturate((t - 0.4) / 0.6);
float isOut = saturate((t - 0.4) * 1000.0);
float inS = inT * inT * (3.0 - 2.0 * inT);
float outF = (1.0 - outT) * (1.0 - outT);
float alpha = lerp(0.55 * inS, 0.45 * outF, isOut);
float spread = tan(clamp(JetHalfAngle, 1.0, 80.0) * 0.0174532925199433);
float width = lerp(0.3 * R, 0.3 * R + outT * (0.8 * R + 0.15 * L * spread), isOut);
float len = lerp(0.2 * L * (0.3 + 0.7 * inS), 0.3 * L * (1.0 - 0.5 * outT), isOut);
SpriteSize = float2(max(0.2, width), max(0.5, len));
float3 tint = lerp(float3(0.80, 0.86, 0.92), float3(0.88, 0.94, 1.0), isOut);
GasColor = float4(tint.x, tint.y, tint.z, alpha);
"""


def one_line(code):
    out = []
    for line in code.replace('\r', '').split('\n'):
        if '//' in line:
            body, comment = line.split('//', 1)
            comment = comment.strip().replace('*/', '* /')
            line = body + (('/* ' + comment + ' */') if comment else '')
        if line.strip():
            out.append(line.strip())
    return ' '.join(out)


def main():
    eal = unreal.EditorAssetLibrary
    if eal.does_asset_exist(DST):
        eal.delete_asset(DST)
    eal.duplicate_asset(SRC, DST)
    base = DST + '.' + DST.rsplit('/', 1)[1]
    spawn = unreal.find_object(None, base + ':GasJetSpawn.NiagaraScriptSource_0.NiagaraGraph_0.NiagaraNodeCustomHlsl_0')
    update = unreal.find_object(None, base + ':GasJetUpdate.NiagaraScriptSource_0.NiagaraGraph_0.NiagaraNodeCustomHlsl_0')
    renderer = unreal.find_object(None, base + ':GasJetEmitter_0.NiagaraSpriteRendererProperties_0')
    if not (spawn and update and renderer):
        raise RuntimeError('NS_GasJet layout changed: scratch module or sprite renderer not found')
    for node, code in ((spawn, SPAWN_HLSL), (update, UPDATE_HLSL)):
        unreal.SystemLibrary.execute_console_command(None, 'set %s CustomHlsl %s' % (node.get_path_name(), one_line(code)))
    renderer.set_editor_property('alignment', unreal.NiagaraSpriteAlignment.VELOCITY_ALIGNED)
    eal.save_asset(DST, only_if_is_dirty=False)
    unreal.log('Created ' + DST)


main()
