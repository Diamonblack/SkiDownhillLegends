"""Build the three Modern face materials with UnrealEditor-Cmd -run=pythonscript.

Use a separate KitLab project with the Remaster face textures installed and
no previous M_RaceSkin assets. Package the generated materials relative to
Content in Remaster2027/Skin.zip and update the SHA256 in Build-Unreal.ps1.
"""
from pathlib import Path
import unreal as ue

root = Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir()))
if root.name != "KitLab":
    raise RuntimeError("Use a separate KitLab project for material generation")
lib = ue.EditorAssetLibrary
me = ue.MaterialEditingLibrary
base = "/Game/SC16Rider/Remaster2027"
folder = base + "/Materials"
tools = ue.AssetToolsHelpers.get_asset_tools()


def node(kind, x, y, **settings):
    n = me.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
    for k, v in settings.items():
        n.set_editor_property(k, v)
    return n


def connect(src, dest, pin):
    if not me.connect_material_expressions(src, "", dest, pin):
        raise RuntimeError("Cannot connect " + pin)


def output(src, prop, channel=""):
    if not me.connect_material_property(src, channel, getattr(ue.MaterialProperty, "MP_" + prop)):
        raise RuntimeError("Cannot connect " + prop)


def texture(suffix, mode, y):
    tex = lib.load_asset(base + "/Textures/T_2027_Face_" + suffix)
    if not tex:
        raise RuntimeError("Missing face texture " + suffix)
    return node("TextureSample", -1000, y, texture=tex,
                sampler_type=getattr(ue.MaterialSamplerType, "SAMPLERTYPE_" + mode))


for variant in ("male0", "male1", "female0"):
    name = "M_RaceSkin_" + variant
    mat = tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    if not mat:
        raise RuntimeError("Use a clean staging directory")
    mat.set_editor_property("shading_model", ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    albedo = texture(variant + "_D", "COLOR", -400)
    normal = texture("N", "NORMAL", 570)
    rough = texture("R", "MASKS", 260)
    rest = node("PreSkinnedPosition", -1050, 0)
    position = node("VertexInterpolator", -800, 0)
    connect(rest, position, "VS")
    pins = []
    for key in ("Pigment", "RestCM", "Stubble", "FaceUV"):
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    # The remaster reference pose faces +Y, with the lips near Z=164 cm.
    # Shape the lower face in rest space so detail follows both sides of the UV seam.
    skin = node("Custom", -440, -200, description="Winter skin", inputs=pins,
                output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3, code="""
float3 p = RestCM;
float side = abs(p.x);
float cheek = smoothstep(2.0, 4.6, side);
float underGoggles = smoothstep(166.4, 169.3, p.z);
float mouth = length(float2(side / 3.1, (p.z - 164.0) / 1.15));
float jaw = 1.0 - smoothstep(161.2 + 2.4 * cheek, 163.1 + 2.8 * cheek, p.z);
float upperLip = (1.0 - smoothstep(2.1, 3.7, side)) *
                 (1.0 - smoothstep(0.35, 1.06, abs(p.z - 165.35)));
float beard = Stubble * max(jaw, upperLip * 0.62) * smoothstep(0.82, 1.16, mouth);
float3 c = Pigment.rgb * float3(0.92, 0.94, 1.05);
float luma = dot(c, float3(0.213, 0.715, 0.072));
c = lerp(c, luma.xxx, 0.19);
c *= 1.0 - 0.20 * underGoggles;
float3 hair = lerp(c, luma * float3(0.56, 0.52, 0.50), 0.68);
// The mouth cavity has its own UV island. Recess the upper incisors
// behind the top lip, with soft occlusion at the corners.
float inner = smoothstep(0.68, 0.70, FaceUV.x) * (1.0 - smoothstep(0.754, 0.765, FaceUV.x));
float arch = 1.0 - smoothstep(1.35, 2.12, side);
float enamel = inner * arch * (1.0 - smoothstep(0.19, 0.24, FaceUV.y));
float groove = smoothstep(0.41, 0.50, abs(frac((p.x - 0.08) / 0.83 + 0.5) - 0.5));
float shade = lerp(0.46, 0.95, smoothstep(9.4, 10.4, p.y));
return lerp(lerp(c, hair, beard), float3(0.78, 0.74, 0.68) * shade * (1.0 - 0.32 * groove), enamel);
""")
    uv = node("TextureCoordinate", -860, 670)
    connect(uv, skin, "FaceUV")
    connect(albedo, skin, "Pigment")
    connect(position, skin, "RestCM")
    connect(node("Constant", -800, 130, r={"male0": 1., "male1": .42, "female0": 0.}[variant]),
            skin, "Stubble")
    # Keep the lip contour continuous across UV splits and reduced mesh LODs.
    jaw = node("VectorParameter", -1060, 900, parameter_name="JawMotionCM",
               use_custom_primitive_data=True, primitive_data_index=0,
               default_value=ue.LinearColor(0, 0, 0, 0))
    pins = []
    for key in ("RestCM", "JawMotion", "FaceUV"):
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    delta = node("Custom", -420, 910, description="Mandible and lower lip", inputs=pins,
                 output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3, code="""
float side = abs(RestCM.x);
float edge = smoothstep(1.0, 3.3, side);
float split = 164.26 - 0.09 * edge;
float blend = 0.21 + 1.55 * edge;
float lower = 1.0 - smoothstep(split - blend, split + blend, RestCM.z);
// The upper and lower inner lips overlap vertically in the bind pose.
float inside = 1.0 - smoothstep(0.22, 0.28, FaceUV.y);
float lip = smoothstep(0.546, 0.552, FaceUV.y - 0.011 * edge);
float innerJaw = 1.0 - smoothstep(0.59, 0.69, FaceUV.x);
float mask = lerp(lip, innerJaw, inside);
lower = lerp(lower, mask, (1.0 - edge) * smoothstep(8.7, 10.1, RestCM.y) *
             (1.0 - smoothstep(0.55, 1.0, abs(RestCM.z - 164.38))));
// Reveal the edge of the upper dental arch as the lips part. The
// displacement is limited to 5 mm and stays inside the mouth.
float ridge = smoothstep(0.69, 0.72, FaceUV.x) * (1.0 - smoothstep(0.738, 0.765, FaceUV.x));
float teeth = ridge * inside * (1.0 - smoothstep(1.35, 2.15, side));
lower += teeth * min(0.46, 0.50 / max(0.01, length(JawMotion.xyz)));
float front = smoothstep(0.5, 10.1, RestCM.y);
float hinge = 1.0 - smoothstep(3.2, 7.0, side);
return JawMotion.xyz * lower * front * hinge;
""")
    connect(rest, delta, "RestCM")
    connect(jaw, delta, "JawMotion")
    connect(uv, delta, "FaceUV")
    output(delta, "WORLD_POSITION_OFFSET")
    output(skin, "BASE_COLOR")
    output(normal, "NORMAL")
    output(rough, "ROUGHNESS", "R")
    output(node("Constant", -420, 470, r=.23), "SPECULAR")
    if not lib.save_loaded_asset(mat, False):
        raise RuntimeError("Failed to save " + name)
    ue.log("FACE_READY " + name)
