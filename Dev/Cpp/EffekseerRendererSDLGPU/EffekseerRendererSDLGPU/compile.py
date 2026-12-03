#!/usr/bin/env python3
"""Generate SDL_GPU shader headers from the DX11 HLSL sources.

The DX11 renderer's HLSL (../../EffekseerRendererDX11/EffekseerRendererDX11/Shader/*.fx)
is the single source. This script copies it to a temporary directory, rewrites the
resource bindings to the fixed layout SDL_GPU expects, and compiles each entry with
dxc into

  * SPIR-V (SDL_GPU_SHADERFORMAT_SPIRV, Vulkan)
  * DXIL   (SDL_GPU_SHADERFORMAT_DXIL, D3D12, shader model 6.0)

and converts the SPIR-V with spirv-cross into

  * MSL    (SDL_GPU_SHADERFORMAT_MSL, Metal; source text, MSL 2.1, entry point main0)

SDL_GPU binding layout (see SDL_CreateGPUShader):
  vertex   : uniform buffers  -> b#, space1   (SPIR-V set 1)
  fragment : textures/samplers -> t#/s#, space2 (SPIR-V set 2, combined image samplers)
  fragment : uniform buffers  -> b#, space3   (SPIR-V set 3)
  vertex inputs               -> TEXCOORD<location> (D3D12) / Location <n> (SPIR-V)

Rewrites applied to the DX11 sources:
  register(b0)  -> register(b0, space1)   (VS_ConstantBuffer; only vertex shaders use b0)
  register(b1)  -> register(b0, space3)   (PS_ConstantBuffer; only pixel shaders use b1)
  register(tN)  -> register(tN, space2)   + [[vk::combinedImageSampler]] [[vk::binding(N, 2)]]
  register(sN)  -> register(sN, space2)   + [[vk::combinedImageSampler]] [[vk::binding(N, 2)]]
  struct VS_Input members -> TEXCOORD0, 1, 2 ... in declaration order (SV_* kept)
  struct VS_Output / PS_Input members -> [[vk::location(n)]] from the semantic
                                (COLORn -> n, TEXCOORDn -> 2 + n; D3D links by semantic)

Metal has no descriptor sets. SDL_GPU's Metal backend binds uniform buffers at [[buffer(n)]],
sampled textures at [[texture(n)]] and their samplers at [[sampler(n)]], which is the SPIR-V
binding number within each set, so spirv-cross --msl-decoration-binding keeps the layout.
(These shaders use no storage buffers, which would need renumbering after the uniform buffers.)

Requirements: dxc with SPIR-V support and spirv-cross (Vulkan SDK's Bin, or on PATH).
Usage: python compile.py [--dxc PATH]
       python compile.py --msl-only   (keep the SPIR-V / DXIL in the existing headers and only
                                       regenerate the MSL from that SPIR-V; no dxc needed)
"""

import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC_DIR = os.path.normpath(os.path.join(HERE, "..", "..", "EffekseerRendererDX11", "EffekseerRendererDX11", "Shader"))
OUT_DIR = os.path.join(HERE, "ShaderHeader")

# (output name, source file, stage, defines)
ENTRIES = [
    ("sprite_unlit_vs", "sprite_unlit_vs.fx", "vs", []),
    ("sprite_lit_vs", "sprite_lit_vs.fx", "vs", []),
    ("sprite_distortion_vs", "sprite_distortion_vs.fx", "vs", []),
    ("model_unlit_vs", "model_unlit_vs.fx", "vs", ["__INST__=40"]),
    ("model_unlit_ps", "model_unlit_ps.fx", "ps", ["__INST__=40"]),
    ("model_lit_vs", "model_lit_vs.fx", "vs", ["__INST__=40"]),
    ("model_lit_ps", "model_lit_ps.fx", "ps", ["__INST__=40"]),
    ("model_distortion_vs", "model_distortion_vs.fx", "vs", ["__INST__=40"]),
    ("model_distortion_ps", "model_distortion_ps.fx", "ps", ["__INST__=40"]),
    ("ad_sprite_unlit_vs", "ad_sprite_unlit_vs.fx", "vs", []),
    ("ad_sprite_lit_vs", "ad_sprite_lit_vs.fx", "vs", []),
    ("ad_sprite_distortion_vs", "ad_sprite_distortion_vs.fx", "vs", []),
    ("ad_model_unlit_vs", "ad_model_unlit_vs.fx", "vs", ["__INST__=40"]),
    ("ad_model_unlit_ps", "ad_model_unlit_ps.fx", "ps", ["__INST__=40"]),
    ("ad_model_lit_vs", "ad_model_lit_vs.fx", "vs", ["__INST__=40"]),
    ("ad_model_lit_ps", "ad_model_lit_ps.fx", "ps", ["__INST__=40"]),
    ("ad_model_distortion_vs", "ad_model_distortion_vs.fx", "vs", ["__INST__=40"]),
    ("ad_model_distortion_ps", "ad_model_distortion_ps.fx", "ps", ["__INST__=40"]),
]


def rewrite_vs_input(text):
    """Renumber the semantics of every `struct VS_Input` as TEXCOORD0, 1, 2 ..."""

    def fix_struct(m):
        body = m.group(2)
        counter = [0]

        def fix_member(mm):
            semantic = mm.group(2)
            if semantic.upper().startswith("SV_"):
                return mm.group(0)
            s = "%s: TEXCOORD%d;" % (mm.group(1), counter[0])
            counter[0] += 1
            return s

        body = re.sub(r"([^;{}]*?)\s*:\s*([A-Za-z_][A-Za-z_0-9]*)\s*;", fix_member, body)
        return m.group(1) + body + m.group(3)

    return re.sub(r"(struct\s+VS_Input\s*\{)(.*?)(\})", fix_struct, text, flags=re.S)


def varying_location(semantic):
    """SPIR-V links stages by location, D3D by semantic. Give every varying a location
    derived from its semantic so VS_Output and PS_Input agree even when their member
    order differs or the compiler drops unused members."""
    m = re.match(r"([A-Za-z_]+?)(\d*)$", semantic)
    name, index = m.group(1).upper(), int(m.group(2) or "0")
    if name == "COLOR":
        return index
    if name == "TEXCOORD":
        return 2 + index
    sys.exit("unexpected varying semantic: " + semantic)


def rewrite_varyings(text):
    def fix_struct(m):
        body = m.group(2)

        lines = []
        for line in body.split("\n"):
            mm = re.match(r"(\s*)([^#:;]+?)\s*:\s*([A-Za-z_][A-Za-z_0-9]*)\s*;(.*)$", line)
            if mm and not mm.group(3).upper().startswith("SV_"):
                line = "%s[[vk::location(%d)]] %s : %s;%s" % (
                    mm.group(1), varying_location(mm.group(3)), mm.group(2), mm.group(3), mm.group(4))
            lines.append(line)
        return m.group(1) + "\n".join(lines) + m.group(3)

    return re.sub(r"(struct\s+(?:VS_Output|PS_Input)\s*\{)(.*?)(\})", fix_struct, text, flags=re.S)


def rewrite_resources(text):
    text = re.sub(r"register\(\s*b0\s*\)", "register(b0, space1)", text)
    text = re.sub(r"register\(\s*b1\s*\)", "register(b0, space3)", text)

    def tex(m):
        n = m.group(3)
        return "[[vk::combinedImageSampler]] [[vk::binding(%s, 2)]] %s%s: register(t%s, space2)" % (n, m.group(1), m.group(2), n)

    def smp(m):
        n = m.group(3)
        return "[[vk::combinedImageSampler]] [[vk::binding(%s, 2)]] %s%s: register(s%s, space2)" % (n, m.group(1), m.group(2), n)

    text = re.sub(r"(Texture2D(?:<[^>]*>)?\s+)([A-Za-z_][A-Za-z_0-9]*\s*)\s*:\s*register\(\s*t(\d+)\s*\)", tex, text)
    text = re.sub(r"(SamplerState\s+)([A-Za-z_][A-Za-z_0-9]*\s*)\s*:\s*register\(\s*s(\d+)\s*\)", smp, text)
    return text


def compile_one(dxc, src, stage, defines, spirv):
    profile = ("vs_6_0" if stage == "vs" else "ps_6_0")
    out = src + (".spv" if spirv else ".dxil")
    args = [dxc, "-nologo", "-T", profile, "-E", "main", "-Zpc", "-O3", "-Fo", out]
    for d in defines:
        args += ["-D", d]
    if spirv:
        args += ["-spirv", "-fspv-target-env=vulkan1.0", "-fvk-use-dx-layout"]
    args.append(src)
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("dxc failed: %s\n%s%s" % (" ".join(args), r.stdout, r.stderr))
    with open(out, "rb") as f:
        return f.read()


def find_tool(name, explicit=None):
    if explicit:
        return explicit
    sdk = os.environ.get("VULKAN_SDK")
    if sdk:
        for n in (name + ".exe", name):
            p = os.path.join(sdk, "Bin", n)
            if os.path.isfile(p):
                return p
    p = shutil.which(name)
    if p:
        return p
    sys.exit("%s not found (set VULKAN_SDK or put it on PATH)" % name)


def reflect_counts(spv_path):
    """(samplers, uniform buffers) of a SPIR-V module, for SDL_GPUShaderCreateInfo."""
    cross = find_tool("spirv-cross")
    out = spv_path + ".json"
    r = subprocess.run([cross, spv_path, "--reflect", "--output", out], capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("spirv-cross failed: " + r.stdout + r.stderr)
    with open(out, encoding="utf-8") as f:
        d = json.load(f)
    return len(d.get("textures", [])), len(d.get("ubos", []))


def to_msl(spv_path):
    """MSL source for SDL_GPU's Metal backend (see the binding note at the top)."""
    cross = find_tool("spirv-cross")
    out = spv_path + ".metal"
    r = subprocess.run([cross, spv_path, "--msl", "--msl-version", "20100", "--msl-decoration-binding",
                        "--output", out], capture_output=True, text=True)
    if r.returncode != 0:
        sys.exit("spirv-cross --msl failed: " + r.stdout + r.stderr)
    with open(out, "rb") as f:
        return f.read()


def read_c_array(text, name):
    m = re.search(r"static const uint8_t %s\[\] = \{(.*?)\};" % re.escape(name), text, re.S)
    if not m:
        sys.exit("%s not found in the existing header" % name)
    return bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", m.group(1)))


def to_c_array(name, data):
    lines = []
    for i in range(0, len(data), 16):
        lines.append("\t" + ", ".join("0x%02x" % b for b in data[i:i + 16]) + ",")
    return "static const uint8_t %s[] = {\n%s\n};\n" % (name, "\n".join(lines))


def write_header(name, fn, spv_path, spv, dxil):
    header = "// Generated by compile.py from EffekseerRendererDX11/Shader/%s. Do not edit.\n\n" % fn
    samplers, ubos = reflect_counts(spv_path)
    msl = to_msl(spv_path)
    header += "static const uint32_t g_%s_num_samplers = %d;\n" % (name, samplers)
    header += "static const uint32_t g_%s_num_uniform_buffers = %d;\n\n" % (name, ubos)
    header += (to_c_array("g_%s_spirv" % name, spv) + "\n" + to_c_array("g_%s_dxil" % name, dxil) + "\n"
               + to_c_array("g_%s_msl" % name, msl))
    with open(os.path.join(OUT_DIR, name + ".h"), "w", encoding="utf-8", newline="\n") as f:
        f.write(header)
    print("%-26s spirv %6d  dxil %6d  msl %6d" % (name, len(spv), len(dxil), len(msl)))


def regenerate_msl(work):
    for name, fn, _, _ in ENTRIES:
        path = os.path.join(OUT_DIR, name + ".h")
        with open(path, encoding="utf-8") as f:
            text = f.read()
        spv = read_c_array(text, "g_%s_spirv" % name)
        dxil = read_c_array(text, "g_%s_dxil" % name)
        spv_path = os.path.join(work, name + ".spv")
        with open(spv_path, "wb") as f:
            f.write(spv)
        write_header(name, fn, spv_path, spv, dxil)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--dxc")
    ap.add_argument("--msl-only", action="store_true")
    args = ap.parse_args()
    if args.msl_only:
        work = tempfile.mkdtemp(prefix="efk_sdlgpu_")
        try:
            regenerate_msl(work)
        finally:
            shutil.rmtree(work, ignore_errors=True)
        return
    dxc = find_tool("dxc", args.dxc)

    os.makedirs(OUT_DIR, exist_ok=True)
    work = tempfile.mkdtemp(prefix="efk_sdlgpu_")
    try:
        for fn in os.listdir(SRC_DIR):
            if not fn.endswith(".fx"):
                continue
            with open(os.path.join(SRC_DIR, fn), encoding="utf-8-sig") as f:
                text = f.read()
            text = rewrite_resources(rewrite_varyings(rewrite_vs_input(text)))
            with open(os.path.join(work, fn), "w", encoding="utf-8", newline="\n") as f:
                f.write(text)

        for name, fn, stage, defines in ENTRIES:
            src = os.path.join(work, fn)
            spv = compile_one(dxc, src, stage, defines, True)
            dxil = compile_one(dxc, src, stage, defines, False)
            write_header(name, fn, src + ".spv", spv, dxil)
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main()
