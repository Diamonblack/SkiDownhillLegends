"""Run with UnrealEditor-Cmd -run=pythonscript in a clean KitLab project.
Install the Classic, Shared, Normals and Skin packages in KitLab/Content.
Copy the five outputs under Content/Alpine/RiderStudio to the game.
"""
from pathlib import Path
import unreal as ue

if Path(ue.Paths.convert_relative_path_to_full(ue.Paths.project_dir())).name != "KitLab":
    raise RuntimeError("Use an isolated KitLab project")
src = "/Game/SC16Rider/Remaster2027"
dest = "/Game/Alpine/RiderStudio"
lib, me = ue.EditorAssetLibrary, ue.MaterialEditingLibrary


if not lib.does_asset_exist('/Game/SC16Equipment/FX/T_2027_FrostMask'):
    raise RuntimeError('Missing shared equipment textures')


def material(name, source=None):
    if lib.does_asset_exist(dest + "/" + name):
        raise RuntimeError("Use a clean project")
    if source:
        mat = lib.duplicate_asset(src + "/Materials/" + source, dest + "/" + name)
    else:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            name, dest, ue.Material, ue.MaterialFactoryNew())
    if not mat:
        raise RuntimeError(name)
    mat.set_editor_property("used_with_skeletal_mesh", True)
    return mat


def node(kind, x, y, **settings):
    n = me.create_material_expression(mat, getattr(ue, "MaterialExpression" + kind), x, y)
    for k, v in settings.items():
        n.set_editor_property(k, v)
    return n


def texture(key, default, mode, y):
    tex = lib.load_asset(src + "/Textures/T_2027_" + default)
    if not tex:
        raise RuntimeError(default)
    return node("TextureSampleParameter2D", -1150, y, parameter_name=key, texture=tex,
                sampler_type=getattr(ue.MaterialSamplerType, "SAMPLERTYPE_" + mode))


def color(name):
    return node("VectorParameter", -1060, -690, parameter_name=name,
                default_value=ue.LinearColor(1, 1, 1, 1))


def wire(a, b, pin):
    if not me.connect_material_expressions(a, "", b, pin):
        raise RuntimeError(pin)


def output(n, prop="BASE_COLOR", channel=""):
    if not me.connect_material_property(n, channel, getattr(ue.MaterialProperty, "MP_" + prop)):
        raise RuntimeError(prop)


def save():
    if not lib.save_loaded_asset(mat, False):
        raise RuntimeError(mat.get_name())
    ue.log("RIDER_READY " + mat.get_name())


# Keep the rest-space jaw deformation, dental arch and normal maps.
mat = material("M_StudioSkin", "M_RaceSkin_male0")
skin = me.get_material_property_input_node(mat, ue.MaterialProperty.MP_BASE_COLOR)
wire(texture("Portrait", "Face_male0_D", "COLOR", -370), skin, "Pigment")
wire(node("ScalarParameter", -750, 180, parameter_name="Beard", default_value=1.), skin, "Stubble")
tint = node("Multiply", -120, -270)
wire(skin, tint, "A")
wire(color("Tone"), tint, "B")
output(tint)
save()

def inject_dye(root, fabric):
    # Preserve the original wind animation and snow accumulation downstream.
    found = False
    for inp, child in zip(me.get_material_expression_input_names(root),
                          me.get_inputs_for_material_expression(mat, root)):
        if not child:
            continue
        if isinstance(child, ue.MaterialExpressionTextureSample):
            tex = child.get_editor_property("texture")
            if tex and tex.get_name().endswith("_male0_D"):
                wire(fabric, root, inp)
                found = True
        else:
            found |= inject_dye(child, fabric)
    return found


for part in ("Fabric", "RaceSuit", "Boots"):
    source = None if part == "Fabric" else "M_2027_" + part + "_male0"
    mat = material("M_Studio" + part, source)
    pins = []
    for key in ("Ink", "Dye", "Pattern", "UV"):
        pin = ue.CustomInput()
        pin.set_editor_property("input_name", key)
        pins.append(pin)
    fabric = node("Custom", -420, -250, description="Race kit", inputs=pins,
                  output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3, code="""
    float luma = dot(Ink.rgb, float3(0.213, 0.715, 0.072));
    float edge = smoothstep(0.52,0.93,luma);
    float tone = 0.26 + 0.85 * sqrt(saturate(luma));
    float3 base = Dye.rgb * tone;
    float stripe = frac(3.0 * UV.y + 1.5 * UV.x);
    float mask = smoothstep(0.00,0.015,stripe) * (1.0 - smoothstep(0.09,0.105,stripe));
    if (Pattern > 1.5) mask = smoothstep(0.03,0.15,stripe) * (1.0 - smoothstep(0.42,0.53,stripe));
    if (Pattern > 0.5) base = lerp(base, Pattern > 1.5 ? base * 0.27 : float3(.84,.9,.98),mask);
    return lerp(base,Ink.rgb,edge * 0.88);
    """)
    wire(texture("Print", "Suit_male0_D", "COLOR", -380), fabric, "Ink")
    wire(color("DyeColor"), fabric, "Dye")
    wire(node("ScalarParameter", -810, 0, parameter_name="Stripe", default_value=0.), fabric, "Pattern")
    wire(node("TextureCoordinate", -860, 160), fabric, "UV")
    if source:
        parent = me.get_material_property_input_node(mat, ue.MaterialProperty.MP_BASE_COLOR)
        if not inject_dye(parent, fabric):
            raise RuntimeError("Missing albedo on " + part)
    else:
        output(fabric)
        output(texture("Weave", "Suit_N", "NORMAL", 570), "NORMAL")
        output(texture("Finish", "Suit_R", "MASKS", 250), "ROUGHNESS", "R")
    save()

mat = material("M_StudioLens", "M_2027_Visor_male0")
output(color("Mirror"))
save()
