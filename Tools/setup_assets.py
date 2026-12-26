# Imports the CC0 textures and builds the materials and the empty arena map.
# Run with: UnrealEditor-Cmd IronDunes.uproject -run=pythonscript -script=Tools/setup_assets.py
import os
import unreal

root = os.path.abspath(unreal.Paths.project_dir())
tools = unreal.AssetToolsHelpers.get_asset_tools()
mel = unreal.MaterialEditingLibrary
eal = unreal.EditorAssetLibrary
NAMES = ["sand", "grassrock", "asphalt", "brick", "concrete", "armor", "rust"]

for name in NAMES:
    for kind in ("D", "N", "R"):
        task = unreal.AssetImportTask()
        task.filename = os.path.join(root, "SourceArt", "Textures", "T_%s_%s.jpg" % (name, kind))
        task.destination_path = "/Game/Textures"
        task.automated = True
        task.replace_existing = True
        task.save = True
        tools.import_asset_tasks([task])
        tex = unreal.load_asset("/Game/Textures/T_%s_%s" % (name, kind))
        if kind == "N":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        elif kind == "R":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            tex.set_editor_property("srgb", False)
        eal.save_loaded_asset(tex)


def new_material(name):
    path = "/Game/Materials/" + name
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return tools.create_asset(name, "/Game/Materials", unreal.Material, unreal.MaterialFactoryNew())


def node(mat, cls, **props):
    n = mel.create_material_expression(mat, cls, -600, 0)
    for k, v in props.items():
        n.set_editor_property(k, v)
    return n


def custom(mat, code, output_type, inputs):
    pins = []
    for pin_name, _, _ in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", pin_name)
        pins.append(pin)
    n = node(mat, unreal.MaterialExpressionCustom, code=code, output_type=output_type, inputs=pins)
    for pin_name, src, out in inputs:
        mel.connect_material_expressions(src, out, n, pin_name)
    return n


UV = """float3 b = pow(abs(N), 4); b /= (b.x + b.y + b.z);
float3 p = P / Tile;
float2 ux = float2(p.y, -p.z), uy = float2(p.x, -p.z), uz = p.xy;
"""
COLOR = UV + "return (Texture2DSample(Tex, TexSampler, ux).rgb*b.x + Texture2DSample(Tex, TexSampler, uy).rgb*b.y + Texture2DSample(Tex, TexSampler, uz).rgb*b.z) * Tint;"
ROUGH = UV + "return saturate((Texture2DSample(Tex, TexSampler, ux).r*b.x + Texture2DSample(Tex, TexSampler, uy).r*b.y + Texture2DSample(Tex, TexSampler, uz).r*b.z) * Scale);"
NORMAL = UV + """float3 x = float3(Texture2DSample(Tex, TexSampler, ux).rg*2-1, 0); x.z = sqrt(saturate(1-dot(x.xy,x.xy)));
float3 y = float3(Texture2DSample(Tex, TexSampler, uy).rg*2-1, 0); y.z = sqrt(saturate(1-dot(y.xy,y.xy)));
float3 z = float3(Texture2DSample(Tex, TexSampler, uz).rg*2-1, 0); z.z = sqrt(saturate(1-dot(z.xy,z.xy)));
float3 wx = float3(x.z*N.x, x.x+N.y, -x.y+N.z);
float3 wy = float3(y.x+N.x, y.z*N.y, -y.y+N.z);
float3 wz = float3(z.x+N.x, z.y+N.y, z.z*N.z);
return normalize(wx*b.x + wy*b.y + wz*b.z);"""


# Camouflage, dust and paint wear for tank parts. Camo = 0 leaves the plain tinted texture.
CAMO = UV + """struct FCamo {
  float h(float3 p) { p = frac(p*0.3183099 + 0.1); p *= 17.0; return frac(p.x*p.y*p.z*(p.x+p.y+p.z)); }
  float n(float3 x) { float3 i = floor(x), f = frac(x); f = f*f*(3-2*f);
    return lerp(lerp(lerp(h(i), h(i+float3(1,0,0)), f.x), lerp(h(i+float3(0,1,0)), h(i+float3(1,1,0)), f.x), f.y),
                lerp(lerp(h(i+float3(0,0,1)), h(i+float3(1,0,1)), f.x), lerp(h(i+float3(0,1,1)), h(i+float3(1,1,1)), f.x), f.y), f.z); }
};
FCamo c;
float3 t = Texture2DSample(Tex, TexSampler, ux).rgb*b.x + Texture2DSample(Tex, TexSampler, uy).rgb*b.y + Texture2DSample(Tex, TexSampler, uz).rgb*b.z;
if (Camo < 0.5) return t * Tint;
float wear = clamp(dot(t, float3(0.3, 0.6, 0.1)) / AvgLum, 0.45, 1.6);
float3 q = P / 95 + c.n(P / 45) * 0.7;
float3 col = ColA;
col = lerp(col, ColB, smoothstep(0.53, 0.55, c.n(q)));
col = lerp(col, ColC, smoothstep(0.62, 0.64, c.n(q * 1.3 + 19.7)));
col *= wear;
float dust = saturate((DustTop - P.z) / 110) * (0.35 + 0.65 * c.n(P / 23));
col = lerp(col, float3(0.30, 0.22, 0.13), dust * 0.7);
return col * Tint;"""


def surface(name, local):
    m = new_material(name)
    m.set_editor_property("tangent_space_normal", False)
    wp = node(m, unreal.MaterialExpressionWorldPosition)
    vn = node(m, unreal.MaterialExpressionVertexNormalWS)
    pos, nrm = wp, vn
    if local:
        pos = node(m, unreal.MaterialExpressionTransformPosition,
                   transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD,
                   transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
        mel.connect_material_expressions(wp, "", pos, "")
        nrm = node(m, unreal.MaterialExpressionTransform,
                   transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD,
                   transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
        mel.connect_material_expressions(vn, "", nrm, "")
    tile = node(m, unreal.MaterialExpressionScalarParameter, parameter_name="Tile", default_value=300.0)
    scale = node(m, unreal.MaterialExpressionScalarParameter, parameter_name="RoughScale", default_value=1.0)
    metal = node(m, unreal.MaterialExpressionScalarParameter, parameter_name="Metal", default_value=0.0)
    tint = node(m, unreal.MaterialExpressionVectorParameter, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))

    def texobj(param, kind, sampler):
        return node(m, unreal.MaterialExpressionTextureObjectParameter, parameter_name=param,
                    texture=unreal.load_asset("/Game/Textures/T_armor_" + kind), sampler_type=sampler)

    d = texobj("TexD", "D", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    nt = texobj("TexN", "N", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    r = texobj("TexR", "R", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    base = [("P", pos, ""), ("N", nrm, ""), ("Tile", tile, "")]
    f3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
    f1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1
    if local:
        def scalar(n, v):
            return node(m, unreal.MaterialExpressionScalarParameter, parameter_name=n, default_value=v)
        def vector(n):
            return node(m, unreal.MaterialExpressionVectorParameter, parameter_name=n, default_value=unreal.LinearColor(0.2, 0.2, 0.2, 1))
        c = custom(m, CAMO, f3, base + [("Tex", d, ""), ("Tint", tint, ""), ("Camo", scalar("Camo", 0.0), ""),
                                        ("AvgLum", scalar("AvgLum", 0.1), ""), ("DustTop", scalar("DustTop", -1000.0), ""),
                                        ("ColA", vector("ColA"), ""), ("ColB", vector("ColB"), ""), ("ColC", vector("ColC"), "")])
    else:
        c = custom(m, COLOR, f3, base + [("Tex", d, ""), ("Tint", tint, "")])
    rn = custom(m, ROUGH, f1, base + [("Tex", r, ""), ("Scale", scale, "")])
    nn = custom(m, NORMAL, f3, base + [("Tex", nt, "")])
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    mel.connect_material_property(rn, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mel.connect_material_property(metal, "", unreal.MaterialProperty.MP_METALLIC)
    if local:
        out = node(m, unreal.MaterialExpressionTransform,
                   transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL,
                   transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
        mel.connect_material_expressions(nn, "", out, "")
        nn = out
    mel.connect_material_property(nn, "", unreal.MaterialProperty.MP_NORMAL)
    if local:
        mel.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)


surface("M_World", False)
surface("M_Tank", True)

# Unlit glow for muzzle flashes and fireballs.
m = new_material("M_Glow")
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
color = node(m, unreal.MaterialExpressionVectorParameter, parameter_name="Color", default_value=unreal.LinearColor(10, 4, 1, 1))
mel.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(m)
eal.save_loaded_asset(m)

# Soft-edged translucent puffs for smoke and dust.
m = new_material("M_Smoke")
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
color = node(m, unreal.MaterialExpressionVectorParameter, parameter_name="Color", default_value=unreal.LinearColor(0.2, 0.2, 0.2, 1))
alpha = node(m, unreal.MaterialExpressionScalarParameter, parameter_name="Opacity", default_value=0.5)
vn = node(m, unreal.MaterialExpressionVertexNormalWS)
cam = node(m, unreal.MaterialExpressionCameraVectorWS)
soft = custom(m, "float f = saturate(dot(normalize(N), C)); return A * f * f;", unreal.CustomMaterialOutputType.CMOT_FLOAT1,
              [("N", vn, ""), ("C", cam, ""), ("A", alpha, "")])
mel.connect_material_property(color, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.connect_material_property(soft, "", unreal.MaterialProperty.MP_OPACITY)
mel.recompile_material(m)
eal.save_loaded_asset(m)

# Phones have no sky of their own: they need a dome carrying the atmosphere.
m = new_material("M_Sky")
m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
m.set_editor_property("two_sided", True)
m.set_editor_property("is_sky", True)
view = node(m, unreal.MaterialExpressionSkyAtmosphereViewLuminance)
disk = node(m, unreal.MaterialExpressionSkyAtmosphereLightDiskLuminance)
total = node(m, unreal.MaterialExpressionAdd)
mel.connect_material_expressions(view, "", total, "A")
mel.connect_material_expressions(disk, "", total, "B")
mel.connect_material_property(total, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(m)
eal.save_loaded_asset(m)

if not eal.does_asset_exist("/Game/Maps/Arena"):
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).new_level("/Game/Maps/Arena")
unreal.log("IRONDUNES_SETUP_DONE")

# Photographed trees and bushes (CC0, rubberduck on OpenGameArt) on cut-out cards.
for name in ["spruce0", "spruce1", "spruce2", "spruce3", "spruce4", "bush0", "bush1", "bush2", "bush3"]:
    task = unreal.AssetImportTask()
    task.filename = os.path.join(root, "SourceArt", "Plants", "T_%s.png" % name)
    task.destination_path = "/Game/Plants"
    task.automated = True
    task.replace_existing = True
    task.save = True
    tools.import_asset_tasks([task])
    tex = unreal.load_asset("/Game/Plants/T_" + name)
    tex.set_editor_property("power_of_two_mode", unreal.TexturePowerOfTwoSetting.STRETCH_TO_SQUARE_POWER_OF_TWO)
    tex.set_editor_property("do_scale_mips_for_alpha_coverage", True)
    tex.set_editor_property("alpha_coverage_thresholds", unreal.Vector4(0, 0, 0, 0.33))
    tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    eal.save_loaded_asset(tex)

m = new_material("M_Leaf")
m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
m.set_editor_property("two_sided", True)
m.set_editor_property("tangent_space_normal", False)
tex = node(m, unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="Tex",
           texture=unreal.load_asset("/Game/Plants/T_spruce0"))
tint = node(m, unreal.MaterialExpressionVectorParameter, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
color = node(m, unreal.MaterialExpressionMultiply)
mel.connect_material_expressions(tex, "RGB", color, "A")
mel.connect_material_expressions(tint, "", color, "B")
mel.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
# Leaves close to the camera dissolve, so a bush in front of the lens does not fill the screen.
# The shadow keeps the whole shape.
depth = node(m, unreal.MaterialExpressionPixelDepth)
near = custom(m, "float f = saturate((D - 350) / 400); float n = frac(52.9829189 * frac(dot(Parameters.SvPosition.xy, float2(0.06711056, 0.00583715)))); return f > n ? A : 0;",
              unreal.CustomMaterialOutputType.CMOT_FLOAT1, [("D", depth, ""), ("A", tex, "A")])
mask = node(m, unreal.MaterialExpressionShadowReplace)
mel.connect_material_expressions(near, "", mask, "Default")
mel.connect_material_expressions(tex, "A", mask, "Shadow")
mel.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY_MASK)
# Light every card as if it faced the sky, so neither side turns black.
up = node(m, unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0, 0, 1, 0))
mel.connect_material_property(up, "", unreal.MaterialProperty.MP_NORMAL)
rough = node(m, unreal.MaterialExpressionConstant, r=1.0)
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
spec = node(m, unreal.MaterialExpressionConstant, r=0.05)
mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
mel.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
mel.recompile_material(m)
eal.save_loaded_asset(m)
unreal.log("IRONDUNES_PLANTS_DONE")
