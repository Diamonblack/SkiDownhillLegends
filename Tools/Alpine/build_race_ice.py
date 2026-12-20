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
# The strength is independent of the view and of the existing Fresnel term.
# It drives normal, scattering and clear coat together, including weather fade.
glaze = custom("Edge wear", """
float lane = 1.0 - smoothstep(6.6, 8.6, abs(Metres.y));
float grip = saturate(4.0 * Coat + 0.63 * Packing);
float streak = smoothstep(0.33, 0.65, 0.58 * Bands.r + 0.42 * Cuts.g);
return saturate(Strength * lane * grip * (0.18 + 1.03 * streak)
                * (1.0 - Loose) * smoothstep(0.38, 0.96, Ice));
""", dict(Metres=uv, Packing=(wear, "R"), Loose=(wear, "G"), Bands=bands, Cuts=scuffs,
          Strength=strength, Ice=ice, Coat=original("CUSTOM_DATA0")), 1, 1200, 1470)
surface = custom("Glaze and frost", """
float grain = saturate(0.60 * Cuts.r + 0.40 * Bands.g);
return float4(lerp(Rough, 0.25 + 0.15 * grain, Polish),
              lerp(Spec, 0.74, Polish), lerp(Coat, 0.90, Polish),
              lerp(0.32, 0.10 + 0.17 * grain, Polish));
""", dict(Polish=glaze, Bands=bands, Cuts=scuffs, Coat=original("CUSTOM_DATA0"),
          Rough=original("ROUGHNESS"), Spec=original("SPECULAR")), 4, 1560, 1000)
# Slightly different facet slopes break up the reflection. The engine's BRDF
# supplies the sun, sky, visibility and Fresnel response. No emissive highlights.
normal = custom("Pressed ice facets", """
float2 facets = float2(Bands.g - 0.5, Cuts.g - 0.5) * float2(0.31, 0.39);
return normalize(float3(BaseN.xy * (1.0 - 0.21 * Polish) + Polish * facets, BaseN.z));
""", dict(BaseN=original("NORMAL"), Polish=glaze, Bands=bands, Cuts=scuffs), 3, 1670, 1860)
# A compacted patch scatters less white light than loose snow. Preserve the
# original dye, ski grooves, high-frequency detail and course tint.
colour = custom("Reduced diffuse scatter", """
return Diffuse * lerp(float3(1,1,1), float3(0.69,0.82,0.94), Polish);
""", dict(Diffuse=original("BASE_COLOR"), Polish=glaze), 3, 1600, 490)
output(colour, "BASE_COLOR")
output(normal, "NORMAL")
for i, prop in enumerate(("ROUGHNESS", "SPECULAR", "CUSTOM_DATA0", "CUSTOM_DATA1")):
    split = node("ComponentMask", 1950, 1050 + 130*i, r=i==0, g=i==1, b=i==2, a=i==3)
    wire(surface, split, "")
    output(split, prop)
# The D3D12 game capture compiles and validates this graph with the project settings.
if not lib.save_loaded_asset(mat, False):
    raise RuntimeError("Failed to save "+dest)
ue.log("ALPINE_ICE_READY "+dest)

# Keep a separate graph for meshes that provide race coordinates in UV1..3.
# UV0 continues to drive the physical texture scale and the underlying ice.
guided = "/Game/Alpine/FreeKit/M_GuidedRace"
mat = lib.duplicate_asset(dest, guided)
if not mat:
    raise RuntimeError("Cannot derive "+guided)
edges = node("TextureCoordinate", 420, 3100, coordinate_index=1)
profile = node("TextureCoordinate", 420, 3280, coordinate_index=2)
reach = node("TextureCoordinate", 420, 3460, coordinate_index=3)
uv = node("TextureCoordinate", 420, 3700)
world = node("WorldPosition", 420, 3550)
spray = sample(.25, .65, 3900)
grain = sample(1.7, 2.8, 4300)
pigment = custom("Gate dye in surface metres", """
float2 dist = Edges.xy;
float width = max(1.0, dist.x + dist.y);
float edge = min(dist.x, dist.y);
float wear = saturate(0.58 * Spray.g + 0.42 * Grain.r);
float halfWidth = 0.210 + 0.085 * (wear - 0.5);
float d = abs(edge + 0.095 * (Spray.r - 0.5) + 0.055 * (Grain.b - 0.5));
// Derivatives of the signed distance avoid a collapsing footprint at the centre.
float aa = min(0.55, 0.52 * fwidth(edge));
float core = 1.0 - smoothstep(max(0.0, halfWidth - 0.068 - aa), halfWidth + 0.055 + aa, d);
float mist = (1.0 - smoothstep(0.11, 0.50 + aa, d)) * (0.25 + 0.28 * wear);
float longitudinal = max(core * (0.935 + 0.065 * wear), mist);
// A short spray tail belongs only to the active arm, never the opposite edge.
float2 span = Reach.xy * width - dist;
float across = max(span.x - 20.0 * (1.0-step(0.01,Reach.x)),
                   span.y - 20.0 * (1.0-step(0.01,Reach.y)));
float fade = smoothstep(-0.18, 0.62, across + 0.31 * (Spray.b - 0.5));
if (max(Reach.x,Reach.y) > 0.99) fade = 1.0;
// One screen pixel covers several metres looking across the hill at a grazing
// angle. World X is continuous along the run, even where half-precision
// UVs would quantize metre stations to steps as large as two metres.
float footprint = min(3.0, 0.01 * fwidth(PositionCm.x));
float oblique = smoothstep(0.10, 0.85, footprint);
// Keep the near stroke slim. At shallow angles bridge the subpixel gaps
// between successive samples, but keep the footprint inside the 3 m profile.
float radius = 0.115 + 0.065 * wear + min(1.90, (0.73 + 0.54 * oblique) * footprint);
float aaX = 0.078 + 0.30 * footprint;
float offset = Profile.x + (0.10 * (Spray.r - 0.5) + 0.048 * (Grain.g - 0.5)) * (1.0 - oblique);
float stroke = 1.0 - smoothstep(max(0.0, radius-aaX), radius+aaX, offset);
float bar = stroke * fade * smoothstep(-0.12, 0.14, edge) * lerp(0.79 + 0.20 * wear, 0.995, oblique);
return saturate(max(longitudinal, bar) * Profile.y);
""", dict(Edges=edges, Profile=profile, Reach=reach, PositionCm=world, Spray=spray, Grain=grain), 1, 1420, 3240)
dye = custom("Absorption in sprayed snow", """
float3 blue = float3(0.011, 0.203, 0.51);
return Diffuse * lerp(float3(1,1,1), blue, Amount);
""", dict(Diffuse=original("BASE_COLOR"), Amount=pigment), 3, 2440, 520)
output(dye, "BASE_COLOR")
# Reduce the white glint over pigment without adding emissive light in shade.
for i, (prop, target) in enumerate((("ROUGHNESS", .56), ("SPECULAR", .20), ("CUSTOM_DATA0", .09))):
    response = custom("Dye "+prop, f"return lerp(Base, {target}, Amount);",
                      dict(Base=original(prop), Amount=pigment), 1, 2460, 1130+i*220)
    output(response, prop)
if not lib.save_loaded_asset(mat, False):
    raise RuntimeError("Failed to save "+guided)
ue.log("ALPINE_DYE_READY "+guided)
