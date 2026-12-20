"""Build the optional race-ice material in a clean KitLab project from M_BankedRace."""
from pathlib import Path
import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
if root.name != "KitLab":
    raise RuntimeError("Run in a separate KitLab staging project")
lib = ue.EditorAssetLibrary
me = ue.MaterialEditingLibrary
base = "/Game/Alpine/FreeKit/M_BankedRace"
dest = "/Game/Alpine/FreeKit/M_PolishedRace"
if lib.does_asset_exist(dest):
    raise RuntimeError("Use a clean staging directory")
mat = lib.duplicate_asset(base, dest)
if not mat:
    raise RuntimeError("Missing M_BankedRace or dependencies")

def node(name, x, y, **props):
    obj = me.create_material_expression(mat, getattr(ue, "MaterialExpression"+name), x, y)
    for k, v in props.items():
        obj.set_editor_property(k, v)
    return obj

def wire(src, dst, port):
    obj, pin = src if isinstance(src, tuple) else (src, "")
    if not me.connect_material_expressions(obj, pin, dst, port):
        raise RuntimeError(f"Missing material pin {obj}.{pin} -> {dst}.{port}")

def output(src, prop):
    if not me.connect_material_property(src, "", getattr(ue.MaterialProperty, "MP_"+prop)):
        raise RuntimeError("Cannot connect "+prop)

def original(prop):
    obj = me.get_material_property_input_node(mat, getattr(ue.MaterialProperty, "MP_"+prop))
    if not obj:
        raise RuntimeError("Missing source "+prop)
    return obj

def custom(title, code, inputs, kind, x, y):
    pins = []
    for key in inputs:
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    obj = node("Custom", x, y, description=title, inputs=pins, code=code,
               output_type=getattr(ue.CustomMaterialOutputType, "CMOT_FLOAT"+str(kind)))
    for key, value in inputs.items():
        wire(value, obj, key)
    return obj

# UV0 uses metres along the piste and signed distance across it. Mip-filtered
# texture detail stays fixed on the ice as the camera travels past it.
uv = node("TextureCoordinate", 420, 1600)
wear = node("VertexColor", 420, 1900)
mask = lib.load_asset("/Game/SC16World2027/Piste/Textures/T_Piste2027_MacroMask")
def sample(sx, sy, y):
    freq = node("Constant2Vector", 430, y, r=sx, g=sy)
    scaled = node("Multiply", 640, y)
    wire(uv, scaled, "A")
    wire(freq, scaled, "B")
    tex = node("TextureSample", 840, y, texture=mask,
               sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    wire(scaled, tex, "UVs")
    return (tex, "RGB")

bands = sample(.115, .37, 2200)
scuffs = sample(.47, .83, 2550)
strength = node("ScalarParameter", 820, 1860, parameter_name="IcePolish", default_value=1.)
ice = node("ScalarParameter", 820, 1990, parameter_name="IceIntensity", default_value=1.)
surface = custom("Edge wear / glaze / grain", """
float lane = 1.0 - smoothstep(6.6, 8.6, abs(Metres.y));
float grip = saturate(4.0 * Coat + 0.63 * Packing);
float streak = smoothstep(0.31, 0.68, 0.58 * Bands.r + 0.42 * Cuts.g);
float glaze = saturate(Strength * lane * grip * (0.32 + 0.95 * streak)
                      * (1.0 - Loose) * smoothstep(0.38, 0.96, Ice));
float grain = saturate(0.60 * Cuts.r + 0.40 * Bands.g);
return float4(lerp(Rough, 0.26 + 0.13 * grain, glaze),
              lerp(Spec, 0.77, glaze), lerp(Coat, 0.91, glaze),
              lerp(0.32, 0.105 + 0.16 * grain, glaze));
""", dict(Metres=uv, Packing=(wear, "R"), Loose=(wear, "G"), Bands=bands, Cuts=scuffs,
          Strength=strength, Ice=ice, Coat=original("CUSTOM_DATA0"), Rough=original("ROUGHNESS"),
          Spec=original("SPECULAR")), 4, 1250, 1200)
# Slightly different facet slopes break up the reflection. The engine's BRDF
# supplies the sun, sky, visibility and Fresnel response. No emissive highlights.
normal = custom("Pressed ice facets", """
float polish = saturate(4.0 * Coat) * (1.0 - smoothstep(6.6, 8.6, abs(Metres.y))) * Strength * smoothstep(0.38, 0.96, Ice);
float2 facets = float2(Bands.g - 0.5, Cuts.g - 0.5) * float2(0.15, 0.21);
return normalize(float3(BaseN.xy * (1.0 - 0.28 * polish) + polish * facets, BaseN.z));
""", dict(BaseN=original("NORMAL"), Coat=original("CUSTOM_DATA0"), Metres=uv, Strength=strength, Ice=ice, Bands=bands, Cuts=scuffs), 3, 1670, 1860)
output(normal, "NORMAL")
for i, prop in enumerate(("ROUGHNESS", "SPECULAR", "CUSTOM_DATA0", "CUSTOM_DATA1")):
    split = node("ComponentMask", 1720, 1050 + 130*i, r=i==0, g=i==1, b=i==2, a=i==3)
    wire(surface, split, "")
    output(split, prop)
# The D3D12 game capture compiles and validates this graph with the project settings.
if not lib.save_loaded_asset(mat, False):
    raise RuntimeError("Failed to save "+dest)
ue.log("ALPINE_ICE_READY "+dest)
