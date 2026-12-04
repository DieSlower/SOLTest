# SOLTest
# Copyright © 2026 Acid Rain Studios LLC
#
# Creates (or, with -SOLRebuild, rebuilds in place) the target zoom panel composite (issue #56 part 56e, SDD 56 4.5.4
# and 4.5.6), idempotent:
#   /Game/SOL/UI/M_SOLTargetZoomPanel
#       User-interface domain, translucent (the Opacity parameter is the HUD's fade-in). One Custom node:
#       - the eye pass (final colour HDR: exposure, bloom and grading in linear light, no tone curve) sampled at
#         0.5 + (uv - 0.5) / Magnification (the split plan's magnification about the centre; 1 when not split);
#       - while NearEnabled: the near pass (scene colour HDR, colour premultiplied, alpha = transmittance, 1 = nothing
#         drawn) times NearExposureScale composited as near.rgb + eye.rgb x near.a (the engine's premultiplied blend);
#         up to OccluderCount discs (Occluder0..3 = direction x, direction y, signed edge distance, radius; capture
#         px from the centre, y down) zero the near layer and set the transmittance to 1 inside, with the signed
#         distance of SOLTargetZoom::OccluderSignedDistancePx (its cancellation-free form), anti-aliased over 1 px;
#       - one display curve for both layers: the engine's Filmic tone curve at its default film settings (a port of
#         TonemapCommon.ush FilmToneMap with the blue correction of PostProcessCombineLUTs.usf; the gamut expansion and
#         grading are already in the eye pass, the near layer has neither: only saturated colours differ), then the
#         sRGB encoding;
#       - the overlay effect in display space, scaled by EffectsStrength (0 = an unmodified picture): a dark device
#         px row every PANEL_SCANLINE_PERIOD_PX rows, the hologram idle sweep band (SOL::HoloMenu IDLE_SWEEP_*), the
#         edge darkening over the outer PANEL_EDGE_FRACTION of the side.
#       - the pilot G vision grade on the composite, so both layers lose vision together like the main view (the
#         captures are ungraded): VisionTint and the cos^4 VisionVignette (panel space) on the linear colour, then
#         VisionSaturation in AP1 before the film curve (the engine's order: PostProcessTonemap.usf scales by the
#         tint and vignette, PostProcessCombineLUTs.usf saturates before FilmToneMap); neutral by default;
#       - OutputLinear: 1 (default) returns linear colour, the sRGB decode of the display value, for a Slate brush
#         (Slate's pixel shader sRGB-encodes after the material, SlateElementPixelShader.usf GammaCorrect; 56g draws
#         the picture through the HUD's Slate shape layer); 0 returns the display value for a Canvas tile or
#         DrawMaterialToRenderTarget. (Not SOURCE_IN_LINEAR_SPACE: SlateShaderCommon.ush defines it only after the
#         material code is included, so an #if on it is always false, SDD 46 4.7.)
# Every default is read from Source/SOLTest/SOLConstants.h except the film settings (FILM_PINS below, the engine's
# defaults, kept here with their source); the parameter names must match SOL::TargetZoomPanelParams and the asset
# paths SOL::Paths::TARGET_ZOOM_PANEL_MATERIAL and TARGET_ZOOM_PANEL_DEFAULT_TEXTURE. The texture parameters default
# to that texture, 1x1 linear black with alpha 1 (an empty near layer), which this script creates when missing; the
# HUD (56g) draws the picture only while there is a target and a capture exists for it.
# Run (editor closed):
#   UnrealEditor-Cmd.exe SOLTest.uproject -run=pythonscript
#       -script="<abs path>/Tools/UI/create_target_zoom_panel_material.py" -unattended [-SOLRebuild]
#       [-SOLOnly=M_SOLTargetZoomPanel]
# Without -SOLRebuild an existing asset is left untouched. -SOLOnly=<name>[,<name>] limits the run to those assets.
import os
import re

import unreal

CONSTANTS_FILE = os.path.join(unreal.Paths.project_dir(), "Source", "SOLTest", "SOLConstants.h")
COMMAND_LINE = unreal.SystemLibrary.get_command_line()
REBUILD = ("-solrebuild" in COMMAND_LINE.lower()) or bool(globals().get("SOL_REBUILD"))
ONLY_MATCH = re.search(r"-SOLOnly=([A-Za-z0-9_,]+)", COMMAND_LINE, re.IGNORECASE)
ONLY = {name.lower() for name in ONLY_MATCH.group(1).split(",")} if ONLY_MATCH else None
ACES_INCLUDE = "/Engine/Private/ACES/ACESCommon.ush"   # The ACES matrices and helpers FilmToneMap uses (no uniforms)

# The engine's default film settings (UE 5.8 Engine/Private/Scene.cpp FPostProcessSettings: Filmic method, slope 0.88,
# toe 0.55, shoulder 0.26, black clip 0, white clip 0.04, blue correction 0.6); the world's post-process volume does
# not override them, so the panel's curve matches the main view's
FILM_PINS = [("FilmSlope", 0.88), ("FilmToe", 0.55), ("FilmShoulder", 0.26), ("FilmBlackClip", 0.0),
    ("FilmWhiteClip", 0.04), ("BlueCorrection", 0.6)]

MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary

_SOURCE = None


# Logs one line with the script's prefix
def log(text):
    unreal.log("create_target_zoom_panel_material: " + text)


# Returns the text of SOLConstants.h (cached)
def source_text():
    global _SOURCE
    if _SOURCE is None:
        _SOURCE = open(CONSTANTS_FILE, encoding="utf-8").read()
    return _SOURCE


# Returns the body of a namespace SOL::<name> block (four-space indented, closed by its own brace)
def namespace_block(name):
    match = re.search(r"\n    namespace " + name + r"\s*\{(.*?)\n    \}", source_text(), re.S)
    if match is None:
        raise RuntimeError("create_target_zoom_panel_material: namespace SOL::%s not found" % name)
    return match.group(1)


# Returns a numeric constant of a SOL namespace (or of SOL itself), so the material cannot drift from the C++
def constant(name, scope=None):
    text = namespace_block(scope) if scope is not None else source_text()
    match = re.search(r"\b" + name + r"\s*=\s*([-0-9.eE+]+)f?\s*;", text)
    if match is None:
        raise RuntimeError("create_target_zoom_panel_material: %s not found" % name)
    return float(match.group(1))


# Returns a TEXT("...") constant of a SOL namespace
def text_constant(name, scope):
    match = re.search(r"\b" + name + r'\s*=\s*TEXT\("([^"]+)"\)', namespace_block(scope))
    if match is None:
        raise RuntimeError("create_target_zoom_panel_material: %s::%s not found" % (scope, name))
    return match.group(1)


# Returns the TEXT("...") entries of a constant array of a SOL namespace
def text_array(name, scope):
    match = re.search(r"\b" + name + r"\[\]\s*=\s*\{(.*?)\};", namespace_block(scope), re.S)
    if match is None:
        raise RuntimeError("create_target_zoom_panel_material: %s::%s[] not found" % (scope, name))
    return re.findall(r'TEXT\("([^"]+)"\)', match.group(1))


# Returns (package path, folder, asset name) of a SOL::Paths constant "/Game/A/B.B"
def asset_path(name):
    package = text_constant(name, "Paths").split(".")[0]
    folder, asset = package.rsplit("/", 1)
    return package, folder, asset


PANEL_HLSL = r"""// SOL target zoom panel (SDD 56 4.5.4): eye magnified, near over it by its transmittance, occluder cut, one film
// curve for both layers, then the overlay effect in display space
const float side = max(CaptureSide, 1.0);
const float m = max(Magnification, 1.0);
const float3 eye = max(Texture2DSample(EyeTex, EyeTexSampler, 0.5 + (UV - 0.5) / m).rgb, 0.0);

// Near layer: premultiplied colour and transmittance, cut by the occluder discs (OccluderSignedDistancePx: p in capture
// px from the centre, y down; (o.z - p.n) + p_t^2 / (|p - c| + (c - p.n)) while the centre lies ahead, else |p - c| - r)
float3 nearRgb = 0.0;
float transmit = 1.0;
if (NearEnabled > 0.5)
{
    const float4 nearSample = Texture2DSample(NearTex, NearTexSampler, UV);
    const float2 p = (UV - 0.5) * side;
    float keep = 1.0;
    const int count = (int)clamp(OccluderCount, 0.0, 4.0);
    for (int i = 0; i < count; ++i)
    {
        const float4 o = i == 0 ? Occ0 : (i == 1 ? Occ1 : (i == 2 ? Occ2 : Occ3));
        const float along = p.x * o.x + p.y * o.y;
        const float across = p.y * o.x - p.x * o.y;
        const float toward = (o.z + o.w) - along;
        const float toCentre = sqrt(toward * toward + across * across);
        const float denominator = toCentre + toward;
        const float d = toward >= 0.0 ? (o.z - along) + (denominator > 0.0 ? across * across / denominator : 0.0)
            : toCentre - o.w;
        keep *= saturate(d + 0.5);
    }
    nearRgb = max(nearSample.rgb, 0.0) * NearExposure * keep;
    transmit = lerp(1.0, saturate(nearSample.a), keep);
}
float3 c = nearRgb + eye * transmit;

// Pilot G vision on the composite (both layers alike): tint and cos^4 vignette on the linear colour (the tonemapper's
// order; panel space, centre 0, corners at radius sqrt(2))
c *= max(VisionTint, 0.0);
const float2 vignettePos = (2.0 * UV - 1.0) * max(VisionVignette, 0.0);
const float vignetteMask = rcp(1.0 + dot(vignettePos, vignettePos));
c *= vignetteMask * vignetteMask;

// Film curve (TonemapCommon.ush FilmToneMap at the default film settings, with the LUT's blue correction)
const float3x3 sRGB_2_AP1 = mul(XYZ_2_AP1_MAT, mul(D65_2_D60_CAT, sRGB_2_XYZ_MAT));
const float3x3 AP1_2_sRGB = mul(XYZ_2_sRGB_MAT, mul(D60_2_D65_CAT, AP1_2_XYZ_MAT));
const float3x3 AP1_2_AP0 = mul(XYZ_2_AP0_MAT, AP1_2_XYZ_MAT);
const float3x3 AP0_2_AP1 = mul(XYZ_2_AP1_MAT, AP0_2_XYZ_MAT);
const float3x3 BlueCorrect = { 0.9404372683, -0.0183068787, 0.0778696104, 0.0083786969, 0.8286599939, 0.1629613092,
    0.0005471261, -0.0008833746, 1.0003362486 };
const float3x3 BlueCorrectInv = { 1.06318, 0.0233956, -0.0865726, -0.0106337, 1.20632, -0.19569, -0.000590887,
    0.00105248, 0.999538 };
const float3x3 BlueCorrectAP1 = mul(AP0_2_AP1, mul(BlueCorrect, AP1_2_AP0));
const float3x3 BlueCorrectInvAP1 = mul(AP0_2_AP1, mul(BlueCorrectInv, AP1_2_AP0));
float3 ap1 = mul(sRGB_2_AP1, c);
ap1 = max(lerp(dot(ap1, AP1_RGB2Y), ap1, VisionSaturation), 0.0);   // G vision saturation (the LUT's ColorCorrect)
ap1 = lerp(ap1, mul(BlueCorrectAP1, ap1), BlueCorrection);

// RRT glow and red modifier in AP0
float3 ap0 = mul(AP1_2_AP0, ap1);
const float saturation = rgb_2_saturation(ap0);
const float shaped = sigmoid_shaper((saturation - 0.4) / 0.2);
ap0 *= 1.0 + glow_fwd(rgb_2_yc(ap0), 0.05 * shaped, 0.08);
const float hueWeight0 = smoothstep(0.0, 1.0, 1.0 - abs(2.0 * center_hue(rgb_2_hue(ap0), 0.0) / 135.0));
ap0.r += hueWeight0 * hueWeight0 * saturation * (0.03 - ap0.r) * (1.0 - 0.82);

// Toe, straight and shoulder segments in log space (AP1 working colour, pre and post desaturation)
float3 w = max(mul(AP0_2_AP1_MAT, ap0), 0.0);
w = lerp(dot(w, AP1_RGB2Y), w, 0.96);
const float toeScale = 1.0 + FilmBlackClip - FilmToe;
const float shoulderScale = 1.0 + FilmWhiteClip - FilmShoulder;
const float bt = (0.18 + FilmBlackClip) / toeScale - 1.0;
const float toeMatch = FilmToe > 0.8 ? (1.0 - FilmToe - 0.18) / FilmSlope + log10(0.18)
    : log10(0.18) - 0.5 * log((1.0 + bt) / (1.0 - bt)) * (toeScale / FilmSlope);
const float straightMatch = (1.0 - FilmToe) / FilmSlope - toeMatch;
const float shoulderMatch = FilmShoulder / FilmSlope - straightMatch;
const float3 logColor = log10(max(w, 1e-10));   // (a zero channel would give -inf and a NaN in the blend below)
const float3 straight = FilmSlope * (logColor + straightMatch);
float3 toe = -FilmBlackClip + (2.0 * toeScale) / (1.0 + exp((-2.0 * FilmSlope / toeScale) * (logColor - toeMatch)));
float3 shoulder = (1.0 + FilmWhiteClip)
    - (2.0 * shoulderScale) / (1.0 + exp((2.0 * FilmSlope / shoulderScale) * (logColor - shoulderMatch)));
toe = select(logColor < toeMatch, toe, straight);
shoulder = select(logColor > shoulderMatch, shoulder, straight);
float3 t = saturate((logColor - toeMatch) / (shoulderMatch - toeMatch));
t = shoulderMatch < toeMatch ? 1.0 - t : t;
t = (3.0 - 2.0 * t) * t * t;
float3 tone = lerp(toe, shoulder, t);
tone = max(lerp(dot(tone, AP1_RGB2Y), tone, 0.93), 0.0);
ap1 = lerp(tone, mul(BlueCorrectInvAP1, tone), BlueCorrection);
const float3 film = saturate(mul(AP1_2_sRGB, ap1));

// sRGB encoding (the main view's output device)
float3 display = select(film <= 0.0031308, 12.92 * film, 1.055 * pow(max(film, 0.0031308), 1.0 / 2.4) - 0.055);

// Overlay effect, scaled by the strength (screen-fixed scanlines and sweep, edge darkening)
const float s = max(Strength, 0.0);
const float row = floor(Parameters.SvPosition.y);
display *= 1.0 - ScanDarken * s * (row - ScanPeriod * floor(row / ScanPeriod) < 0.5 ? 1.0 : 0.0);
const float sweepY = frac(Time / max(SweepPeriod, 1e-3));
display *= 1.0 + SweepIntensity * s * (1.0 - smoothstep(0.0, max(SweepHalf, 1e-4), abs(UV.y - sweepY)));
const float edge = min(min(UV.x, 1.0 - UV.x), min(UV.y, 1.0 - UV.y));
display *= 1.0 - EdgeDarken * s * (1.0 - smoothstep(0.0, max(EdgeFraction, 1e-4), edge));

// Output mode: linear for a Slate brush (Slate sRGB-encodes afterwards), the display value for a Canvas tile
const float3 linearOut = select(display <= 0.04045, display / 12.92, pow((max(display, 0.04045) + 0.055) / 1.055, 2.4));
return OutputLinear > 0.5 ? linearOut : display;"""


# Adds an expression of the given class at an editor position
def add(material, cls, x, y):
    return MEL.create_material_expression(material, cls, x, y)


# Adds a scalar parameter with a default
def scalar(material, name, value, x, y):
    node = add(material, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


# Adds a vector parameter with a default
def vector(material, name, value, x, y):
    node = add(material, unreal.MaterialExpressionVectorParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("default_value", value)
    return node


# Adds a time node wrapped to a period (the sweep's: float time stays exact over a long session)
def time_node(material, period, x, y):
    node = add(material, unreal.MaterialExpressionTime, x, y)
    node.set_editor_property("override_period", True)
    node.set_editor_property("period", period)
    return node


# Adds a linear-colour texture object parameter (clamp addressing comes from the render targets)
def texture_object(material, name, default_texture, x, y):
    node = add(material, unreal.MaterialExpressionTextureObjectParameter, x, y)
    node.set_editor_property("parameter_name", name)
    node.set_editor_property("texture", default_texture)
    node.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    return node


# Returns the panel's default texture (1x1 linear black, alpha 1, uncompressed), importing it from a generated TGA
# when missing
def ensure_default_texture():
    package, folder, name = asset_path("TARGET_ZOOM_PANEL_DEFAULT_TEXTURE")
    if EAL.does_asset_exist(package):
        return EAL.load_asset(package)
    source = os.path.join(unreal.Paths.project_saved_dir(), name + ".tga")
    # Uncompressed true-colour TGA header (18 bytes, 32 bpp, top-left origin, 8 alpha bits), one BGRA pixel
    header = bytes([0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 32, 0x28])
    with open(source, "wb") as handle:
        handle.write(header + bytes([0, 0, 0, 255]))
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", folder)
    task.set_editor_property("destination_name", name)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    os.remove(source)
    texture = EAL.load_asset(package)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
    texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    texture.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)
    EAL.save_loaded_asset(texture)
    log("built %s" % package)
    return texture


# Builds the panel material graph
def build_panel(material):
    # A parameter name from SOL::TargetZoomPanelParams by its constant's name
    p = lambda key: text_constant(key, "TargetZoomPanelParams")
    occluders = text_array("OCCLUDERS", "TargetZoomPanelParams")
    if len(occluders) != 4 or constant("MAX_OCCLUDERS", "TargetZoom") != 4:
        raise RuntimeError("create_target_zoom_panel_material: the HLSL holds exactly 4 occluder discs")
    placeholder = ensure_default_texture()

    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_UI)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)

    variable_pins = ["UV", "EyeTex", "NearTex", "Magnification", "NearEnabled", "NearExposure", "CaptureSide",
        "OccluderCount", "Occ0", "Occ1", "Occ2", "Occ3", "Strength", "Time", "VisionSaturation", "VisionTint",
        "VisionVignette", "OutputLinear"]
    constant_pins = [("ScanPeriod", constant("PANEL_SCANLINE_PERIOD_PX", "TargetZoom")),
        ("ScanDarken", constant("PANEL_SCANLINE_DARKEN", "TargetZoom")),
        ("EdgeDarken", constant("PANEL_EDGE_DARKEN", "TargetZoom")),
        ("EdgeFraction", constant("PANEL_EDGE_FRACTION", "TargetZoom")),
        ("SweepHalf", constant("PANEL_SWEEP_HALF_WIDTH_FRACTION", "TargetZoom")),
        ("SweepPeriod", constant("IDLE_SWEEP_PERIOD_S", "HoloMenu")),
        ("SweepIntensity", constant("IDLE_SWEEP_INTENSITY", "HoloMenu"))] + FILM_PINS
    custom = add(material, unreal.MaterialExpressionCustom, -400, 0)
    custom.set_editor_property("description", "SOLTargetZoomPanel")
    custom.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    custom.set_editor_property("code", PANEL_HLSL)
    custom.set_editor_property("include_file_paths", [ACES_INCLUDE])
    inputs = []
    for name in variable_pins + [pin for pin, _ in constant_pins]:
        custom_input = unreal.CustomInput()
        custom_input.set_editor_property("input_name", name)
        inputs.append(custom_input)
    custom.set_editor_property("inputs", inputs)

    # Variable inputs: the UVs, the two passes, the per-capture scalars and discs, the strength and the time
    uv = add(material, unreal.MaterialExpressionTextureCoordinate, -1200, -600)
    uv.set_editor_property("coordinate_index", 0)
    eye = texture_object(material, p("EYE_TEXTURE"), placeholder, -1200, -500)
    near = texture_object(material, p("NEAR_TEXTURE"), placeholder, -1200, -350)
    sources = {
        "UV": uv, "EyeTex": eye, "NearTex": near,
        "Magnification": scalar(material, p("MAGNIFICATION"), 1.0, -1200, -200),
        "NearEnabled": scalar(material, p("NEAR_ENABLED"), 0.0, -1200, -120),
        "NearExposure": scalar(material, p("NEAR_EXPOSURE_SCALE"), 1.0, -1200, -40),
        "CaptureSide": scalar(material, p("CAPTURE_SIDE_PX"), 315.0, -1200, 40),
        "OccluderCount": scalar(material, p("OCCLUDER_COUNT"), 0.0, -1200, 120),
        "Strength": scalar(material, p("EFFECTS_STRENGTH"), constant("HUD_EFFECTS_DEFAULT", "Settings"), -1200, 520),
        "Time": time_node(material, constant("IDLE_SWEEP_PERIOD_S", "HoloMenu"), -1200, 600),
        "VisionSaturation": scalar(material, p("VISION_SATURATION"), 1.0, -1200, 680),
        "VisionTint": vector(material, p("VISION_TINT"), unreal.LinearColor(1.0, 1.0, 1.0, 1.0), -1200, 760),
        "VisionVignette": scalar(material, p("VISION_VIGNETTE"), 0.0, -1200, 840),
        "OutputLinear": scalar(material, p("OUTPUT_LINEAR"), 1.0, -1200, 920),
    }
    for index, name in enumerate(occluders):
        sources["Occ%d" % index] = vector(material, name, unreal.LinearColor(1.0, 0.0, 1.0e30, 0.0), -1200,
            200 + 80 * index)
    for pin, node in sources.items():
        # A vector parameter's default output is its RGB; the discs need all four channels
        MEL.connect_material_expressions(node, "RGBA" if re.fullmatch(r"Occ\d", pin) else "", custom, pin)
    for index, (pin, value) in enumerate(constant_pins):
        node = add(material, unreal.MaterialExpressionConstant, -800, 300 + 60 * index)
        node.set_editor_property("r", value)
        MEL.connect_material_expressions(node, "", custom, pin)
    MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    opacity = scalar(material, p("OPACITY"), 1.0, -400, 300)
    MEL.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)


# Returns whether an asset is selected by -SOLOnly
def selected(name):
    return ONLY is None or name.lower() in ONLY


# Creates the material, or rebuilds its graph in place with -SOLRebuild
def ensure_material(path_constant, builder):
    package, folder, name = asset_path(path_constant)
    if not selected(name):
        log("%s skipped (not in -SOLOnly)" % package)
        return
    if EAL.does_asset_exist(package):
        if not REBUILD:
            log("%s exists (pass -SOLRebuild to rebuild)" % package)
            return
        material = EAL.load_asset(package)
        # delete_all_material_expressions leaves some nodes behind, so delete one by one until none are left
        for _ in range(8):
            expressions = list(MEL.get_material_expressions(material))
            if not expressions:
                break
            for expression in expressions:
                MEL.delete_material_expression(material, expression)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material,
            unreal.MaterialFactoryNew())
    builder(material)
    MEL.recompile_material(material)
    EAL.save_loaded_asset(material)
    log("built %s" % package)


ensure_material("TARGET_ZOOM_PANEL_MATERIAL", build_panel)
